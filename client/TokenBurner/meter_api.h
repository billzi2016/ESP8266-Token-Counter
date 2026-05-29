#pragma once

#include <ESP8266WiFi.h>

#include "types.h"

// 从 FastAPI 服务端获取当前计量状态。
//
// 只有同时满足下面三个条件时才返回 true：
// 1. 设备已经配置了可用的 Server 地址
// 2. HTTP 请求本身成功
// 3. 响应 JSON 能被正确解析成 MeterStatus
bool fetchMeterStatus(WiFiClient& wifiClient, const DeviceConfig& config, MeterStatus& outStatus);
