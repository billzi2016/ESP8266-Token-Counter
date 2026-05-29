"""服务端 token 聚合状态。

这里不关心具体 provider 的细节，只负责把请求生命周期和 usage 累计
折算成一个统一的、可被硬件轮询消费的状态快照。
"""

from __future__ import annotations

from collections import deque
from dataclasses import dataclass
from threading import Lock
from time import monotonic, time
from typing import Deque


@dataclass
class TokenEvent:
    """单次 usage 记录在速率窗口中的表示。"""

    ts: float
    tokens: int


class MeterState:
    def __init__(self, rate_window_seconds: int) -> None:
        """初始化聚合状态容器。

        rate_window_seconds 决定 current_rate_per_sec 的滑动窗口大小。
        """

        self._lock = Lock()
        self._total_tokens_burned = 0
        self._rate_window_seconds = rate_window_seconds
        self._recent_events: Deque[TokenEvent] = deque()
        self._active_requests = 0
        self._active_model = ""
        self._last_provider = ""
        self._last_updated_ts = 0.0

    def request_started(self, provider: str, model: str) -> None:
        """标记一个上游请求开始。

        这个状态会影响 is_generating 和当前活跃模型显示。
        """

        with self._lock:
            self._active_requests += 1
            # 这里记录“最近一次开始请求”的模型和 provider，
            # 让硬件端在请求尚未结束时也能看到当前活跃来源。
            if model:
                self._active_model = model
            if provider:
                self._last_provider = provider

    def request_finished(self) -> None:
        """标记一个上游请求结束。"""

        with self._lock:
            if self._active_requests > 0:
                self._active_requests -= 1

    def record_usage(
        self,
        provider: str,
        model: str,
        prompt_tokens: int,
        completion_tokens: int,
        total_tokens: int,
    ) -> None:
        """记录一次真实 usage。

        total_tokens 优先使用上游直接给出的总量；如果上游只返回输入 / 输出
        拆分字段，就退化成 prompt + completion 的和。
        """

        now_mono = monotonic()
        now_wall = time()
        normalized_total = max(total_tokens, prompt_tokens + completion_tokens)

        if normalized_total <= 0:
            # 没有拿到有效 token 数时，不污染累计状态。
            return

        with self._lock:
            self._total_tokens_burned += normalized_total
            self._recent_events.append(TokenEvent(ts=now_mono, tokens=normalized_total))
            self._last_updated_ts = now_wall
            # usage 真正落账时再次刷新模型和 provider，
            # 避免某些失败请求把“活跃模型”误留在错误值上。
            if model:
                self._active_model = model
            if provider:
                self._last_provider = provider
            self._trim_events(now_mono)

    def snapshot(self) -> dict[str, object]:
        """生成给前端硬件使用的统一状态快照。"""

        now_mono = monotonic()

        with self._lock:
            self._trim_events(now_mono)
            # 当前速率不是瞬时值，而是滑动窗口平均值。
            # 这样机械动作和 LED 闪烁会稳定很多，不会因为单个大请求剧烈跳变。
            window_tokens = sum(event.tokens for event in self._recent_events)
            current_rate_per_sec = window_tokens / self._rate_window_seconds
            return {
                "total_tokens_burned": self._total_tokens_burned,
                "current_rate_per_sec": round(current_rate_per_sec, 2),
                "active_model": self._active_model,
                "is_generating": self._active_requests > 0,
                "active_requests": self._active_requests,
                "last_provider": self._last_provider,
                "last_updated_ts": self._last_updated_ts,
            }

    def _trim_events(self, now_mono: float) -> None:
        """清理掉滑动窗口之外的旧事件。"""

        cutoff = now_mono - self._rate_window_seconds
        while self._recent_events and self._recent_events[0].ts < cutoff:
            self._recent_events.popleft()
