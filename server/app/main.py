"""FastAPI 服务入口。

这个模块只负责三件事：
1. 创建应用
2. 初始化共享资源
3. 暴露基础健康检查和设备轮询接口
"""

from contextlib import asynccontextmanager

import httpx
from fastapi import FastAPI, Request

from app.config import settings
from app.proxy import router as proxy_router
from app.state import MeterState


@asynccontextmanager
async def lifespan(app: FastAPI):
    """在应用生命周期内持有共享资源。

    这里集中管理：
    - 发往上游模型服务的异步 HTTP 客户端
    - 记录 token 聚合状态的 MeterState
    """

    # 共享 HTTP 客户端可以复用连接池，避免每次代理请求都重新建连。
    app.state.http_client = httpx.AsyncClient(timeout=settings.request_timeout_seconds)
    # MeterState 负责把多个 provider 的 usage 汇总成一个硬件可消费的统一快照。
    app.state.meter_state = MeterState(rate_window_seconds=settings.rate_window_seconds)
    try:
        yield
    finally:
        # 开发态热重载和正常退出时，都显式关闭连接池，避免遗留悬挂连接。
        await app.state.http_client.aclose()


app = FastAPI(
    title="TokenBurner Server",
    version="0.1.0",
    lifespan=lifespan,
)

app.include_router(proxy_router)


@app.get("/health")
async def health() -> dict[str, str]:
    """最小健康检查接口。"""

    return {"status": "ok"}


@app.get("/api/meter/status")
async def meter_status(request: Request) -> dict[str, object]:
    """给 ESP8266 轮询使用的统一状态接口。"""

    return request.app.state.meter_state.snapshot()
