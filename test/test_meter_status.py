#!/usr/bin/env python3
"""请求本项目状态接口，验证代理统计结果是否已经进入累计状态。"""

from __future__ import annotations

import json
import os
import sys
import urllib.error
import urllib.request


SERVER_BASE_URL = os.getenv("SERVER_BASE_URL", "http://127.0.0.1:8000").rstrip("/")
REQUEST_TIMEOUT_SECONDS = 30


def get_text(url: str) -> tuple[int, str]:
    """发送 GET 请求并返回状态码与响应文本。"""

    request = urllib.request.Request(url, method="GET")

    try:
        with urllib.request.urlopen(request, timeout=REQUEST_TIMEOUT_SECONDS) as response:
            return response.getcode(), response.read().decode("utf-8", errors="replace")
    except urllib.error.HTTPError as exc:
        return exc.code, exc.read().decode("utf-8", errors="replace")


def main() -> int:
    """请求 meter 状态接口并打印关键统计字段。"""

    url = f"{SERVER_BASE_URL}/api/meter/status"
    print(f"[状态测试] 请求地址: {url}")

    status_code, response_text = get_text(url)
    print(f"[状态测试] HTTP 状态码: {status_code}")
    print("[状态测试] 原始响应:")
    print(response_text)

    try:
        parsed = json.loads(response_text)
    except json.JSONDecodeError:
        print("[状态测试] 响应不是合法 JSON。")
        return 1

    print(f"[状态测试] total_tokens_burned = {parsed.get('total_tokens_burned')!r}")
    print(f"[状态测试] current_rate_per_sec = {parsed.get('current_rate_per_sec')!r}")
    print(f"[状态测试] active_model = {parsed.get('active_model')!r}")
    print(f"[状态测试] is_generating = {parsed.get('is_generating')!r}")
    print(f"[状态测试] active_requests = {parsed.get('active_requests')!r}")
    print(f"[状态测试] last_provider = {parsed.get('last_provider')!r}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
