#include "config_store.h"

#include <cstring>

#include "constants.h"

void initializeDefaultConfig(DeviceConfig& config) {
  // 先整体清零，再填入我们确定需要的默认项。
  memset(&config, 0, sizeof(config));
  config.serverPort = DEFAULT_SERVER_PORT;
  strncpy(config.statusPath, DEFAULT_STATUS_PATH, sizeof(config.statusPath) - 1);
}

void loadDeviceConfig(DeviceConfig& config) {
  EEPROM.get(0, config);

  if (strncmp(config.magic, CONFIG_MAGIC, strlen(CONFIG_MAGIC)) != 0) {
    // 如果签名不对，说明 EEPROM 里不是有效配置，直接回退默认值。
    initializeDefaultConfig(config);
    return;
  }

  // 手动补 '\0'，防止 EEPROM 里的脏数据造成字符串越界。
  config.magic[sizeof(config.magic) - 1] = '\0';
  config.wifiSsid[sizeof(config.wifiSsid) - 1] = '\0';
  config.wifiPassword[sizeof(config.wifiPassword) - 1] = '\0';
  config.serverHost[sizeof(config.serverHost) - 1] = '\0';
  config.statusPath[sizeof(config.statusPath) - 1] = '\0';

  if (config.serverPort == 0) {
    // 端口为 0 对业务无意义，这里自动补默认端口。
    config.serverPort = DEFAULT_SERVER_PORT;
  }

  if (strlen(config.statusPath) == 0) {
    // 状态路径留空时自动补默认接口。
    strncpy(config.statusPath, DEFAULT_STATUS_PATH, sizeof(config.statusPath) - 1);
  }
}

void saveDeviceConfig(DeviceConfig& config) {
  // 每次保存前都重新写入签名，确保后续读取能识别这是有效配置。
  memset(config.magic, 0, sizeof(config.magic));
  strncpy(config.magic, CONFIG_MAGIC, sizeof(config.magic) - 1);
  EEPROM.put(0, config);
  EEPROM.commit();
}

bool hasWifiConfig(const DeviceConfig& config) {
  return strlen(config.wifiSsid) > 0;
}

bool hasServerConfig(const DeviceConfig& config) {
  // 这里要求 host / port / path 三者同时存在，避免拼出半残 URL。
  return strlen(config.serverHost) > 0 &&
         config.serverPort > 0 &&
         strlen(config.statusPath) > 0;
}

String buildMeterStatusUrl(const DeviceConfig& config) {
  if (!hasServerConfig(config)) {
    return "";
  }

  // 固件当前假设与本地 FastAPI 网关走 HTTP 明文通信。
  String url = "http://";
  url += String(config.serverHost);
  url += ":";
  url += String(config.serverPort);
  url += String(config.statusPath);
  return url;
}

String ipToString(const IPAddress& ip) {
  return String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + "." + String(ip[3]);
}

String subnetPrefixFrom(const IPAddress& ip, const IPAddress& mask) {
  String prefix = "";
  for (int i = 0; i < 4; ++i) {
    if (mask[i] == 255) {
      // 这里只提取子网掩码中“完整固定”的前缀段。
      // 例如 /24 会得到 192.168.31. 这样的推荐前缀。
      prefix += String(ip[i]);
      prefix += ".";
      continue;
    }
    break;
  }
  return prefix;
}

String recommendedHostPrefix() {
  if (WiFi.status() != WL_CONNECTED) {
    return "";
  }
  // 只有真正连上目标 Wi-Fi 后，设备才知道自己的实际局域网网段。
  return subnetPrefixFrom(WiFi.localIP(), WiFi.subnetMask());
}
