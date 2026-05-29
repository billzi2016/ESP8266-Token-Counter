"""统一代理与真实 token 提取模块。

这里是整个服务端最关键的部分：
1. 把请求转发给真实上游
2. 从返回内容里提取 usage / eval_count
3. 把结果写入全局 MeterState，供硬件轮询
"""

from __future__ import annotations

import json
from dataclasses import dataclass
from typing import Any

import httpx
from fastapi import APIRouter, HTTPException, Request
from fastapi.responses import Response, StreamingResponse

from app.config import settings
from app.state import MeterState

router = APIRouter()

# 这些是 hop-by-hop 头，不应该被代理层原样转发。
HOP_BY_HOP_HEADERS = {
    "connection",
    "content-length",
    "host",
    "keep-alive",
    "proxy-authenticate",
    "proxy-authorization",
    "te",
    "trailers",
    "transfer-encoding",
    "upgrade",
}


@dataclass
class UsageAccumulator:
    """流式 / 非流式响应共用的 usage 累加器。

    之所以单独做一个累加器，是因为：
    - 非流式响应可以一次性解析
    - 流式响应必须边转发边解析
    最终两者都要汇总成统一的 usage 结构。
    """

    provider: str
    model_hint: str = ""
    prompt_tokens: int = 0
    completion_tokens: int = 0
    total_tokens: int = 0
    model: str = ""
    _buffer: bytes = b""

    def update_from_payload(self, payload: dict[str, Any]) -> None:
        """尝试从一个 JSON 片段里提取模型名和 usage。"""

        model = extract_model(payload)
        if model:
            # 流式场景下模型名可能很早就出现，所以一旦抓到就先保留。
            self.model = model

        usage = extract_usage(self.provider, payload)
        if not usage:
            return

        # 某些流式接口会在后续片段里逐步补全 usage。
        # 这里取 max，避免后来的小值把更完整的结果覆盖掉。
        self.prompt_tokens = max(self.prompt_tokens, usage["prompt_tokens"])
        self.completion_tokens = max(self.completion_tokens, usage["completion_tokens"])
        self.total_tokens = max(self.total_tokens, usage["total_tokens"])

    def feed_stream_chunk(self, chunk: bytes) -> None:
        """把流式返回的字节块持续喂给累加器。"""

        self._buffer += chunk

        while b"\n" in self._buffer:
            # 按行切分是为了兼容 SSE 的 data: 行和 Ollama 的逐行 JSON。
            raw_line, self._buffer = self._buffer.split(b"\n", 1)
            line = raw_line.strip()
            if not line:
                continue

            if self.provider == "ollama":
                self._handle_ollama_line(line)
            else:
                self._handle_sse_line(line)

    def finalize(self) -> dict[str, Any]:
        """结束解析，输出统一格式的 usage 结果。"""

        if self.provider == "ollama" and self._buffer.strip():
            # Ollama 最后一行有时不会带换行，这里在收尾阶段再补解析一次。
            self._handle_ollama_line(self._buffer.strip())
        self._buffer = b""
        return {
            "provider": self.provider,
            "model": self.model or self.model_hint,
            "prompt_tokens": self.prompt_tokens,
            "completion_tokens": self.completion_tokens,
            "total_tokens": max(self.total_tokens, self.prompt_tokens + self.completion_tokens),
        }

    def _handle_sse_line(self, line: bytes) -> None:
        """解析 OpenAI / Anthropic 常见的 SSE data: 行。"""

        if not line.startswith(b"data:"):
            return

        payload_text = line[5:].strip().decode("utf-8", errors="ignore")
        if not payload_text or payload_text == "[DONE]":
            return

        try:
            payload = json.loads(payload_text)
        except json.JSONDecodeError:
            return

        if isinstance(payload, dict):
            self.update_from_payload(payload)

    def _handle_ollama_line(self, line: bytes) -> None:
        """解析 Ollama 逐行 JSON 流。"""

        try:
            payload = json.loads(line.decode("utf-8", errors="ignore"))
        except json.JSONDecodeError:
            return

        if isinstance(payload, dict):
            self.update_from_payload(payload)


def get_meter_state(request: Request) -> MeterState:
    """从 FastAPI app.state 里取全局计量状态。"""
    return request.app.state.meter_state


def get_http_client(request: Request) -> httpx.AsyncClient:
    """从 FastAPI app.state 里取共享 HTTP 客户端。"""
    return request.app.state.http_client


def filter_request_headers(headers: httpx.Headers) -> dict[str, str]:
    """过滤掉不应该继续转发给上游的 hop-by-hop 请求头。"""
    return {key: value for key, value in headers.items() if key.lower() not in HOP_BY_HOP_HEADERS}


def filter_response_headers(headers: httpx.Headers) -> dict[str, str]:
    """过滤掉不应该原样回传给客户端的 hop-by-hop 响应头。"""
    return {key: value for key, value in headers.items() if key.lower() not in HOP_BY_HOP_HEADERS}


def parse_json_body(body: bytes) -> dict[str, Any]:
    """把请求体尽量解析成 JSON 对象，失败时返回空字典。"""
    if not body:
        return {}
    try:
        payload = json.loads(body.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError):
        # 解析失败时不抛异常，因为代理层仍然可能需要把原始 body 透传给上游。
        return {}
    return payload if isinstance(payload, dict) else {}


def extract_model(payload: dict[str, Any]) -> str:
    """尽量从不同 provider 的返回结构里提取模型名。"""
    model = payload.get("model")
    if isinstance(model, str):
        return model

    response_obj = payload.get("response")
    if isinstance(response_obj, dict):
        # OpenAI responses 风格有时把模型信息包在 response 对象里。
        nested_model = response_obj.get("model")
        if isinstance(nested_model, str):
            return nested_model

    message_obj = payload.get("message")
    if isinstance(message_obj, dict):
        # 某些 provider 会把模型信息挂在 message 结构下。
        nested_model = message_obj.get("model")
        if isinstance(nested_model, str):
            return nested_model

    return ""


def extract_usage(provider: str, payload: dict[str, Any]) -> dict[str, int] | None:
    """根据 provider 分派到不同的 usage 提取逻辑。"""
    if provider == "openai":
        return extract_openai_usage(payload)
    if provider == "anthropic":
        return extract_anthropic_usage(payload)
    if provider == "ollama":
        return extract_ollama_usage(payload)
    return None


def extract_openai_usage(payload: dict[str, Any]) -> dict[str, int] | None:
    """提取 OpenAI 兼容接口的 usage。"""
    usage = payload.get("usage")
    if not isinstance(usage, dict):
        response_obj = payload.get("response")
        if isinstance(response_obj, dict):
            usage = response_obj.get("usage")

    if not isinstance(usage, dict):
        # 没有 usage 时不做猜测，保持“只统计明确返回的真实值”。
        return None

    prompt_tokens = coerce_int(usage.get("prompt_tokens", usage.get("input_tokens", 0)))
    completion_tokens = coerce_int(usage.get("completion_tokens", usage.get("output_tokens", 0)))
    total_tokens = coerce_int(usage.get("total_tokens", prompt_tokens + completion_tokens))
    return {
        "prompt_tokens": prompt_tokens,
        "completion_tokens": completion_tokens,
        "total_tokens": total_tokens,
    }


def extract_anthropic_usage(payload: dict[str, Any]) -> dict[str, int] | None:
    """提取 Anthropic messages 接口的 usage。"""
    usage = payload.get("usage")

    if not isinstance(usage, dict):
        message_obj = payload.get("message")
        if isinstance(message_obj, dict):
            usage = message_obj.get("usage")

    if not isinstance(usage, dict):
        return None

    # Anthropic 常见返回是 input_tokens / output_tokens，本地在这里合并成总量。
    prompt_tokens = coerce_int(usage.get("input_tokens", 0))
    completion_tokens = coerce_int(usage.get("output_tokens", 0))
    total_tokens = prompt_tokens + completion_tokens
    return {
        "prompt_tokens": prompt_tokens,
        "completion_tokens": completion_tokens,
        "total_tokens": total_tokens,
    }


def extract_ollama_usage(payload: dict[str, Any]) -> dict[str, int] | None:
    """提取 Ollama 最终响应里的 eval 计数字段。"""
    if "prompt_eval_count" not in payload and "eval_count" not in payload:
        return None

    # Ollama 没有 total_tokens 字段，所以这里按输入评估数 + 输出评估数折算。
    prompt_tokens = coerce_int(payload.get("prompt_eval_count", 0))
    completion_tokens = coerce_int(payload.get("eval_count", 0))
    total_tokens = prompt_tokens + completion_tokens
    return {
        "prompt_tokens": prompt_tokens,
        "completion_tokens": completion_tokens,
        "total_tokens": total_tokens,
    }


def coerce_int(value: Any) -> int:
    """把 provider 返回的数值安全转换成 int。"""
    try:
        return int(value)
    except (TypeError, ValueError):
        return 0


async def forward_buffered_request(
    request: Request,
    provider: str,
    upstream_url: str,
) -> Response:
    """转发普通非流式请求，并在返回后一次性记录 usage。"""

    meter_state = get_meter_state(request)
    http_client = get_http_client(request)
    body = await request.body()
    payload = parse_json_body(body)
    model_hint = payload.get("model", "") if isinstance(payload.get("model"), str) else ""

    # 请求刚进入代理层就先登记活跃状态，这样 ESP 端能即时看到“正在生成”。
    meter_state.request_started(provider, model_hint)

    try:
        upstream_response = await http_client.request(
            request.method,
            upstream_url,
            headers=filter_request_headers(request.headers),
            content=body,
        )
    except httpx.HTTPError as exc:
        # 上游网络错误统一包装成 502，明确问题出在代理到上游这一跳。
        raise HTTPException(status_code=502, detail=str(exc)) from exc
    finally:
        # 请求生命周期结束后先把 active_requests 减掉。
        # usage 统计放在后面单独记录，不依赖请求仍然处于 active 状态。
        meter_state.request_finished()

    accumulator = UsageAccumulator(provider=provider, model_hint=model_hint)
    content_type = upstream_response.headers.get("content-type", "")

    if "application/json" in content_type:
        try:
            parsed = upstream_response.json()
        except json.JSONDecodeError:
            parsed = None
        if isinstance(parsed, dict):
            accumulator.update_from_payload(parsed)

    # 即使没有 usage，这里也统一 finalize，保持非流式和流式的收尾路径一致。
    usage = accumulator.finalize()
    meter_state.record_usage(
        provider=usage["provider"],
        model=usage["model"],
        prompt_tokens=usage["prompt_tokens"],
        completion_tokens=usage["completion_tokens"],
        total_tokens=usage["total_tokens"],
    )

    return Response(
        content=upstream_response.content,
        status_code=upstream_response.status_code,
        headers=filter_response_headers(upstream_response.headers),
        media_type=upstream_response.headers.get("content-type"),
    )


async def forward_streaming_request(
    request: Request,
    provider: str,
    upstream_url: str,
) -> StreamingResponse:
    """转发流式请求，并在字节流转发过程中同步累积 usage。"""

    meter_state = get_meter_state(request)
    http_client = get_http_client(request)
    body = await request.body()
    payload = parse_json_body(body)
    model_hint = payload.get("model", "") if isinstance(payload.get("model"), str) else ""

    # 流式请求持续时间更长，所以更需要尽早更新活跃状态。
    meter_state.request_started(provider, model_hint)

    try:
        upstream_stream = await http_client.stream(
            request.method,
            upstream_url,
            headers=filter_request_headers(request.headers),
            content=body,
        )
    except httpx.HTTPError as exc:
        meter_state.request_finished()
        raise HTTPException(status_code=502, detail=str(exc)) from exc

    accumulator = UsageAccumulator(provider=provider, model_hint=model_hint)

    async def body_iterator() -> Any:
        """边把上游字节流返回给客户端，边尝试解析 usage。"""
        try:
            async for chunk in upstream_stream.aiter_bytes():
                # 这里的解析是旁路行为，不修改原始 chunk 内容。
                accumulator.feed_stream_chunk(chunk)
                yield chunk
        finally:
            # 流结束时统一落一次 usage，确保硬件看到的是最终计数。
            usage = accumulator.finalize()
            meter_state.record_usage(
                provider=usage["provider"],
                model=usage["model"],
                prompt_tokens=usage["prompt_tokens"],
                completion_tokens=usage["completion_tokens"],
                total_tokens=usage["total_tokens"],
            )
            meter_state.request_finished()
            await upstream_stream.aclose()

    return StreamingResponse(
        body_iterator(),
        status_code=upstream_stream.status_code,
        headers=filter_response_headers(upstream_stream.headers),
        media_type=upstream_stream.headers.get("content-type"),
    )


def should_stream(provider: str, payload: dict[str, Any]) -> bool:
    """根据 provider 约定判断这次请求是否应走流式转发。"""
    if provider == "ollama":
        # Ollama 的默认习惯更接近“默认流式”，除非显式关闭。
        return payload.get("stream", True) is not False
    # OpenAI / Anthropic 则按显式 stream=true 才走流式。
    return payload.get("stream", False) is True


@router.post("/proxy/openai/v1/chat/completions")
async def proxy_openai_chat_completions(request: Request) -> Response:
    """代理 OpenAI chat/completions。"""
    body = await request.body()
    payload = parse_json_body(body)
    upstream_url = f"{settings.openai_base_url.rstrip('/')}/v1/chat/completions"

    if should_stream("openai", payload):
        request._body = body
        return await forward_streaming_request(request, "openai", upstream_url)

    request._body = body
    return await forward_buffered_request(request, "openai", upstream_url)


@router.post("/proxy/openai/v1/responses")
async def proxy_openai_responses(request: Request) -> Response:
    """代理 OpenAI responses。"""
    body = await request.body()
    payload = parse_json_body(body)
    upstream_url = f"{settings.openai_base_url.rstrip('/')}/v1/responses"

    if should_stream("openai", payload):
        request._body = body
        return await forward_streaming_request(request, "openai", upstream_url)

    request._body = body
    return await forward_buffered_request(request, "openai", upstream_url)


@router.post("/proxy/anthropic/v1/messages")
async def proxy_anthropic_messages(request: Request) -> Response:
    """代理 Anthropic messages。"""
    body = await request.body()
    payload = parse_json_body(body)
    upstream_url = f"{settings.anthropic_base_url.rstrip('/')}/v1/messages"

    if should_stream("anthropic", payload):
        request._body = body
        return await forward_streaming_request(request, "anthropic", upstream_url)

    request._body = body
    return await forward_buffered_request(request, "anthropic", upstream_url)


@router.post("/proxy/ollama/api/chat")
async def proxy_ollama_chat(request: Request) -> Response:
    """代理 Ollama chat。"""
    body = await request.body()
    payload = parse_json_body(body)
    upstream_url = f"{settings.ollama_base_url.rstrip('/')}/api/chat"

    if should_stream("ollama", payload):
        request._body = body
        return await forward_streaming_request(request, "ollama", upstream_url)

    request._body = body
    return await forward_buffered_request(request, "ollama", upstream_url)


@router.post("/proxy/ollama/api/generate")
async def proxy_ollama_generate(request: Request) -> Response:
    """代理 Ollama generate。"""
    body = await request.body()
    payload = parse_json_body(body)
    upstream_url = f"{settings.ollama_base_url.rstrip('/')}/api/generate"

    if should_stream("ollama", payload):
        request._body = body
        return await forward_streaming_request(request, "ollama", upstream_url)

    request._body = body
    return await forward_buffered_request(request, "ollama", upstream_url)
