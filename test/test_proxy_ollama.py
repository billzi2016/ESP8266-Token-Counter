#!/usr/bin/env python3
"""通过本项目代理请求 Ollama，验证代理链路和真实 usage 提取。"""

from __future__ import annotations

import json
import os
import sys
import urllib.error
import urllib.request


SERVER_BASE_URL = os.getenv("SERVER_BASE_URL", "http://127.0.0.1:8000").rstrip("/")
OLLAMA_MODEL = os.getenv("OLLAMA_MODEL", "gpt-oss:120b")
TEST_PROMPT = os.getenv("TEST_PROMPT", "你好，请只回复 OK")
REQUEST_TIMEOUT_SECONDS = 180


def post_json(url: str, payload: dict) -> tuple[int, str]:
    """发送 JSON POST 请求并返回状态码与响应文本。"""

    body = json.dumps(payload).encode("utf-8")
    request = urllib.request.Request(
        url,
        data=body,
        headers={"Content-Type": "application/json"},
        method="POST",
    )

    try:
        with urllib.request.urlopen(request, timeout=REQUEST_TIMEOUT_SECONDS) as response:
            return response.getcode(), response.read().decode("utf-8", errors="replace")
    except urllib.error.HTTPError as exc:
        return exc.code, exc.read().decode("utf-8", errors="replace")


def main() -> int:
    """运行代理测试，并打印代理返回中的真实计数字段。"""

    url = f"{SERVER_BASE_URL}/proxy/ollama/api/generate"
    payload = {
        "model": OLLAMA_MODEL,
        "prompt": TEST_PROMPT,
        "stream": False,
    }

    print(f"[代理测试] 请求地址: {url}")
    print(f"[代理测试] 模型: {OLLAMA_MODEL}")
    print(f"[代理测试] 提示词: {TEST_PROMPT}")

    status_code, response_text = post_json(url, payload)
    print(f"[代理测试] HTTP 状态码: {status_code}")
    print("[代理测试] 原始响应:")
    print(response_text)

    try:
        parsed = json.loads(response_text)
    except json.JSONDecodeError:
        print("[代理测试] 响应不是合法 JSON，无法继续提取字段。")
        return 1

    prompt_eval_count = parsed.get("prompt_eval_count")
    eval_count = parsed.get("eval_count")
    total = None
    if isinstance(prompt_eval_count, int) and isinstance(eval_count, int):
        total = prompt_eval_count + eval_count

    print(f"[代理测试] prompt_eval_count = {prompt_eval_count!r}")
    print(f"[代理测试] eval_count = {eval_count!r}")
    print(f"[代理测试] 推导 total = {total!r}")

    if prompt_eval_count is None or eval_count is None:
        print("[代理测试] 结论: 代理返回里没拿到完整的真实计数字段。")
        return 2

    print("[代理测试] 结论: 代理返回里存在 Ollama 真实计数字段。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
