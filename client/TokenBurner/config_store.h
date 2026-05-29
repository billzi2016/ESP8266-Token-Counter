#pragma once

#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>

#include "types.h"

// 用安全默认值初始化配置。
// 当 EEPROM 里还没有有效配置时，启动流程会回退到这组默认值。
void initializeDefaultConfig(DeviceConfig& config);

// 从 EEPROM 读取配置，并做必要的“归一化”处理。
// 例如：如果端口为空，就补默认端口；如果路径为空，就补默认路径。
void loadDeviceConfig(DeviceConfig& config);

// 把当前配置写回 EEPROM。
void saveDeviceConfig(DeviceConfig& config);

// 启动和运行过程中会频繁用到的配置有效性检查。
bool hasWifiConfig(const DeviceConfig& config);
bool hasServerConfig(const DeviceConfig& config);

// 组装设备在正常运行时轮询的完整状态 URL。
String buildMeterStatusUrl(const DeviceConfig& config);

// 供配置页和 LCD 共用的网络辅助函数。
String ipToString(const IPAddress& ip);
String subnetPrefixFrom(const IPAddress& ip, const IPAddress& mask);
String recommendedHostPrefix();
