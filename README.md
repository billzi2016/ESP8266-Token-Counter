# ESP8266 Token Counter

这是一个把 AI Token 消耗映射成物理电能表跳字、红灯闪烁和 LCD 状态显示的项目。

项目分成两部分：

- `server/`：电脑端 `FastAPI` 代理与聚合服务
- `client/`：Arduino ESP8266 固件

文档也按这个结构拆开：

- 根 [README.md](/Users/bizi/Desktop/GitHub/ESP8266-Token-Counter/README.md)：项目总说明
- [server/README.md](/Users/bizi/Desktop/GitHub/ESP8266-Token-Counter/server/README.md)：服务端说明
- [client/README.md](/Users/bizi/Desktop/GitHub/ESP8266-Token-Counter/client/README.md)：固件端说明

这版结构的重点不是“估算 token”，而是“尽量从真实响应里拿到真实 usage”。只要模型请求经过我们的 `server` 代理，就可以从上游返回的数据里提取真实 token 统计，再给 ESP8266 轮询显示和驱动机械结构。

## 目录结构

```text
.
├── PRD-TokenBurner.md
├── README.md
├── client
│   ├── README.md
│   └── TokenBurner
│       ├── TokenBurner.ino
│       ├── constants.h
│       ├── types.h
│       ├── config_store.h
│       ├── config_store.cpp
│       ├── portal.h
│       ├── portal.cpp
│       ├── meter_api.h
│       ├── meter_api.cpp
│       ├── actuators.h
│       ├── actuators.cpp
│       ├── display.h
│       └── display.cpp
└── server
    ├── README.md
    ├── requirements.txt
    └── app
        ├── __init__.py
        ├── config.py
        ├── main.py
        ├── proxy.py
        └── state.py
```

## 系统架构

```text
AI 客户端 / SDK / 脚本
        |
        v
FastAPI Proxy Server
        |
        +--> 代理 OpenAI / Anthropic / Ollama 请求
        +--> 从真实响应提取 usage / eval_count
        +--> 维护累计 token、速率、当前模型
        |
        v
GET /api/meter/status
        |
        v
ESP8266
        |
        +--> LCD 2004 显示
        +--> L298N 驱动电表线圈
        +--> 面板红灯闪烁
```

## 真实 Token 获取策略

这个项目的统计口径基于“代理统计”。

意思是：

- 客户端不要直接打 OpenAI / Anthropic / Ollama
- 客户端先打本地 `server`
- `server` 再转发给真实上游
- 转发完成后，从真实响应里提取 token 使用量

这样做的好处是统计可靠，不依赖日志猜测，也不需要从终端输出来反推。

### 当前支持思路

#### OpenAI 兼容接口

优先从响应里的 `usage` 读取：

- `prompt_tokens`
- `completion_tokens`
- `total_tokens`

如果是 `responses` 风格响应，也会尝试读取：

- `input_tokens`
- `output_tokens`
- `total_tokens`

#### Anthropic

优先从响应里的 `usage` 读取：

- `input_tokens`
- `output_tokens`

总量按两者相加得到。

#### Ollama

优先从最终响应里的这些字段读取：

- `prompt_eval_count`
- `eval_count`

这组数据是 Ollama 最适合用来做真实统计的来源。

## 统计边界

这里必须说清楚，不然后面你会踩坑。

### 能保证真实统计的前提

- 请求必须经过 `server`
- 上游必须返回 usage 或 eval 相关字段
- 如果使用流式返回，最终流里也要能拿到 usage 或最终计数

### 不能保证精确统计的情况

- 客户端绕过代理，直接访问模型服务
- 某些 SDK 内部封装太深，不让你改 base URL
- 某些流式接口只给文本分块，不给最终 usage

所以这个项目的正确做法不是“猜 token”，而是“统一从代理入口收口”。这也是你说的“一定要真的懂，一定要真的获取”的核心。

## Server 说明

`server/` 是本项目的大脑，负责两件事：

1. 作为代理，把请求转发到真实上游
2. 维护一个给硬件看的统一状态接口

### 提供的状态接口

`GET /api/meter/status`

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

字段含义：

- `total_tokens_burned`：累计 token
- `current_rate_per_sec`：最近一段时间内的 token 平均速率
- `active_model`：最近活跃模型
- `is_generating`：当前是否还有请求在飞
- `active_requests`：当前并发中的请求数
- `last_provider`：最近一次成功记录 usage 的 provider

### 目前预留的代理接口

- `POST /proxy/openai/v1/chat/completions`
- `POST /proxy/openai/v1/responses`
- `POST /proxy/anthropic/v1/messages`
- `POST /proxy/ollama/api/chat`
- `POST /proxy/ollama/api/generate`

这些接口的设计目的不是做一个万能网关，而是先把你最关心的几个来源打通。

## Client 说明

`client/TokenBurner/TokenBurner.ino` 是 ESP8266 固件入口。

当前固件骨架完成的是最小闭环：

- 连接 Wi-Fi
- 轮询 `server` 的 `/api/meter/status`
- 在 LCD 2004 上显示总量、速率、模型和状态
- 根据累计 token 增量换算机械脉冲
- 用 L298N 交替极性输出脉冲
- 根据速率控制红灯闪烁频率

### 为什么要用同名文件夹

Arduino 工程要求主 `.ino` 文件所在目录与文件同名，所以这里采用：

`client/TokenBurner/TokenBurner.ino`

这就是你要求的“`TokenBurner.ino` 再套一层同名文件夹”的标准结构。

## 硬件连接建议

以 NodeMCU ESP8266 为例：

- `D5` -> `L298N IN1`
- `D6` -> `L298N IN2`
- `D7` -> 面板红灯控制
- `D2` -> `I2C SDA`
- `D1` -> `I2C SCL`

供电建议：

- `12V` 给 `L298N`
- 通过 Buck 降压到 `5V` 供 ESP8266 和 LCD
- 全系统共地

## 安全提醒

这个项目的表头部分必须按“低压机械外设”来处理，不能保留原 220V 计量路径。

要点只有几个：

- 不接市电
- 不保留原强电回路
- 线圈只允许短脉冲驱动
- L298N 和线圈都要关注发热
- 出现 ESP 重启时优先检查共地、电源波动、反激干扰

## 本地运行方式

### 1. 启动 server

进入 `server/` 后安装依赖，再启动：

```bash
pip install -r requirements.txt
uvicorn app.main:app --reload --host 0.0.0.0 --port 8000
```

### 2. 设置上游地址

支持通过环境变量调整：

```bash
export OPENAI_BASE_URL=https://api.openai.com
export ANTHROPIC_BASE_URL=https://api.anthropic.com
export OLLAMA_BASE_URL=http://127.0.0.1:11434
```

如果你是本地 Ollama，通常只需要改 `OLLAMA_BASE_URL`，或者保持默认值。

### 3. 首次配置 ESP8266

这版不再要求修改固件里的 Wi‑Fi 和状态接口常量。

首次启动流程改成：

1. 设备启动后进入 AP 配网模式
2. 连接热点 `TokenBurner-Setup`
3. 浏览器打开 `192.168.4.1`
4. 页面扫描并列出附近 SSID，用户选择并填写密码
5. 设备连上目标 Wi‑Fi 后，页面显示实际 `localIP`、`subnetMask`、`gatewayIP`
6. 页面根据真实子网给出 `Server Host` 推荐前缀
7. 用户手动填写完整 `Server Host`、`Port` 和 `Status Path`

默认值：

- `Port`：`8000`
- `Status Path`：`/api/meter/status`

说明：

- 推荐前缀是根据设备实际连上的网络动态生成的，不写死 `192.168.1.*`
- 但不会限制用户修改，用户仍然可以直接输入完整 IP 或主机名

## 推荐接入方式

### OpenAI

把原来打 OpenAI 的地址改成：

`http://你的电脑IP:8000/proxy/openai/v1`

然后客户端继续调用兼容接口，例如：

- `/chat/completions`
- `/responses`

### Anthropic

把消息接口改到：

`http://你的电脑IP:8000/proxy/anthropic/v1/messages`

### Ollama

把原本的本地 Ollama 地址改成：

- `http://你的电脑IP:8000/proxy/ollama/api/chat`
- `http://你的电脑IP:8000/proxy/ollama/api/generate`

这样 `server` 就能作为统一统计入口。

## 当前实现范围

这次先把仓库结构和主干代码搭起来，重点是让后续开发方向清楚，而且代码已经围绕“真实 usage 代理统计”来组织，不是写一个空壳。

当前更偏向：

- 可作为项目骨架直接扩展
- 便于我们下一步继续补细节
- 先打通你最核心的架构约束

还没做的主要是：

- Web 配网界面
- 更完整的流式 usage 提取兼容
- 参数持久化
- 更丰富的 LCD 动画
- 机械表头校准参数界面

## 下一步建议

下一轮最值得继续做的是下面三件事里的一个：

1. 把 `server` 的代理接口继续扩成更完整的 OpenAI 兼容网关
2. 把 `client` 固件补成可直接烧录和可配置的版本
3. 回头再改 [PRD-TokenBurner.md](/Users/bizi/Desktop/GitHub/ESP8266-Token-Counter/PRD-TokenBurner.md)，让它跟现在的目录和实现完全一致

现在仓库已经变成“能落地的结构”，后面我们就可以直接对着具体文件改。
