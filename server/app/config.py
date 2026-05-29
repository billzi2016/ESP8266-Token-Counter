"""服务端配置模块。

统一从环境变量读取上游地址和运行参数，避免把部署环境信息写死在代码里。
"""

from dataclasses import dataclass
import os


@dataclass(frozen=True)
class Settings:
    """服务端配置集合。

    所有字段都提供默认值，这样本地开发时可以零配置启动，
    但生产或实验环境仍然可以通过环境变量覆盖。
    """

    openai_base_url: str = os.getenv("OPENAI_BASE_URL", "https://api.openai.com")
    anthropic_base_url: str = os.getenv("ANTHROPIC_BASE_URL", "https://api.anthropic.com")
    ollama_base_url: str = os.getenv("OLLAMA_BASE_URL", "http://127.0.0.1:11434")
    request_timeout_seconds: float = float(os.getenv("REQUEST_TIMEOUT_SECONDS", "120"))
    rate_window_seconds: int = int(os.getenv("RATE_WINDOW_SECONDS", "10"))


settings = Settings()
