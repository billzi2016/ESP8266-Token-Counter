#include "meter_api.h"

#include <ArduinoJson.h>
#include <ESP8266HTTPClient.h>

#include "config_store.h"

namespace {

bool parseMeterResponse(const String& body, MeterStatus& status) {
  StaticJsonDocument<768> doc;
  DeserializationError error = deserializeJson(doc, body);
  if (error) {
    // 响应不是合法 JSON 时，直接当作无效状态处理。
    return false;
  }

  // 这里的字段名必须和 FastAPI 服务端返回的 JSON 完全一致。
  // 如果以后服务端接口改字段，这里要同步更新。
  status.totalTokens = doc["total_tokens_burned"] | 0ULL;
  status.ratePerSec = doc["current_rate_per_sec"] | 0.0f;
  status.activeModel = String((const char*)(doc["active_model"] | ""));
  status.isGenerating = doc["is_generating"] | false;
  status.valid = true;
  return true;
}

}  // namespace

bool fetchMeterStatus(WiFiClient& wifiClient, const DeviceConfig& config, MeterStatus& outStatus) {
  if (!hasServerConfig(config)) {
    // 没有服务端配置时，不发请求，让上层走“未配置”界面。
    return false;
  }

  // 每次都根据当前配置重新组装 URL，避免配置更新后还在访问旧地址。
  HTTPClient http;
  http.begin(wifiClient, buildMeterStatusUrl(config));
  const int httpCode = http.GET();

  if (httpCode != HTTP_CODE_OK) {
    // 目前只接受 200，其他状态一律按失败处理。
    http.end();
    return false;
  }

  const String response = http.getString();
  const bool parsed = parseMeterResponse(response, outStatus);
  http.end();
  return parsed;
}
