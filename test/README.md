# 测试说明

这个目录放的是针对 `Ollama` 和本项目 `FastAPI` 代理的最小验证脚本。

目标只有一个：

- 验证 `gpt-oss:120b` 的真实返回里是否包含 `prompt_eval_count` 和 `eval_count`
- 验证经过本项目代理后，`/api/meter/status` 是否真的会累计 token

## 文件列表

- `test_ollama_direct.py`
  直接请求本地 `Ollama`，查看原始返回
- `test_proxy_ollama.py`
  通过本项目 `FastAPI` 代理请求 `Ollama`
- `test_meter_status.py`
  请求 `/api/meter/status`，查看累计状态

## 默认值

- `Ollama` 地址：`http://127.0.0.1:11434`
- 代理地址：`http://127.0.0.1:8000`
- 模型名：`gpt-oss:120b`

## 运行方式

```bash
python3 test/test_ollama_direct.py
python3 test/test_proxy_ollama.py
python3 test/test_meter_status.py
```

## 可选环境变量

- `OLLAMA_BASE_URL`
- `SERVER_BASE_URL`
- `OLLAMA_MODEL`
- `TEST_PROMPT`

这些脚本只依赖 Python 标准库，不需要额外安装第三方包。
