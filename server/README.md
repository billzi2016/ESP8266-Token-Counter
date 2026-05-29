# Server 说明

`server/` 是电脑端的 `FastAPI` 代理与聚合服务。

它不是单纯提供一个状态接口，而是这个项目里最关键的“真实 token 统计入口”。

核心职责只有两件事：

1. 代理请求到真实模型上游
2. 从真实响应里提取 usage / eval 计数并聚合

## 目录

```text
server
├── README.md
├── requirements.txt
└── app
    ├── __init__.py
    ├── config.py
    ├── main.py
    ├── proxy.py
    └── state.py
```

## 文件职责

### `app/main.py`

服务入口，负责：

- 创建 FastAPI 应用
- 初始化 HTTP 客户端
- 初始化全局计量状态
- 暴露 `/health`
- 暴露 `/api/meter/status`

### `app/config.py`

读取环境变量配置：

- `OPENAI_BASE_URL`
- `ANTHROPIC_BASE_URL`
- `OLLAMA_BASE_URL`
- `REQUEST_TIMEOUT_SECONDS`
- `RATE_WINDOW_SECONDS`

### `app/state.py`

负责保存运行时状态：

- 累计 token 总量
- 最近窗口内的 token 速率
- 当前是否仍有请求在飞
- 最近活跃模型
- 最近 provider

### `app/proxy.py`

负责真正的代理和 usage 提取。

当前预留的路由是：

- `POST /proxy/openai/v1/chat/completions`
- `POST /proxy/openai/v1/responses`
- `POST /proxy/anthropic/v1/messages`
- `POST /proxy/ollama/api/chat`
- `POST /proxy/ollama/api/generate`

## 为什么这里必须做代理

如果不做代理，就只能：

- 猜日志
- 猜终端输出
- 猜上下文长度

这都不可靠。

你要的“真的能获取 token”，本质上就是：

- 把所有模型请求统一收口
- 从上游真实响应里拿 usage
- 再由硬件端消费这个聚合后的状态

这也是 `server/` 存在的意义。

## 支持的真实统计来源

### OpenAI 兼容

优先读取：

- `usage.prompt_tokens`
- `usage.completion_tokens`
- `usage.total_tokens`

如果是 `responses` 风格，也会尝试读取：

- `usage.input_tokens`
- `usage.output_tokens`

### Anthropic

优先读取：

- `usage.input_tokens`
- `usage.output_tokens`

### Ollama

优先读取：

- `prompt_eval_count`
- `eval_count`

这部分非常关键，因为 Ollama 的最终响应里这两个字段通常就是最适合做真实统计的数据。

## 状态接口

### `GET /api/meter/status`

返回示例：

```json
{
  "total_tokens_burned": 1504200,
  "current_rate_per_sec": 450.0,
  "active_model": "claude-3-5-sonnet",
  "is_generating": true,
  "active_requests": 1,
  "last_provider": "anthropic"
}
```

这个接口是给 ESP8266 轮询用的。

## 启动方式

先安装依赖：

```bash
pip install -r requirements.txt
```

再启动服务：

```bash
uvicorn app.main:app --reload --host 0.0.0.0 --port 8000
```

## 环境变量

默认值写在代码里，但推荐你显式设置：

```bash
export OPENAI_BASE_URL=https://api.openai.com
export ANTHROPIC_BASE_URL=https://api.anthropic.com
export OLLAMA_BASE_URL=http://127.0.0.1:11434
export REQUEST_TIMEOUT_SECONDS=120
export RATE_WINDOW_SECONDS=10
```

## 推荐接入方式

### OpenAI 兼容客户端

把 base URL 改成：

`http://你的电脑IP:8000/proxy/openai/v1`

### Anthropic 客户端

把消息接口改成：

`http://你的电脑IP:8000/proxy/anthropic/v1/messages`

### Ollama 客户端

把目标地址改成：

- `http://你的电脑IP:8000/proxy/ollama/api/chat`
- `http://你的电脑IP:8000/proxy/ollama/api/generate`

## 现在这版的定位

现在这版 `server` 已经不是空目录了，而是一个围绕“真实 usage 代理统计”搭起来的代码骨架。

它适合我们下一步继续做这些事：

- 补更完整的流式 usage 提取
- 增加更多 OpenAI 兼容接口
- 增加请求日志与调试输出
- 增加设备管理和参数配置接口

如果你下一步要继续推进，我建议先对着 [app/proxy.py](/Users/bizi/Desktop/GitHub/ESP8266-Token-Counter/server/app/proxy.py) 和 [client/TokenBurner/TokenBurner.ino](/Users/bizi/Desktop/GitHub/ESP8266-Token-Counter/client/TokenBurner/TokenBurner.ino) 一起收口，因为这两个文件决定了整个闭环是不是“真能跑”。 
