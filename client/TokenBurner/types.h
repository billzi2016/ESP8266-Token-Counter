#pragma once

#include <Arduino.h>

#include "constants.h"

// 服务端返回的核心状态。
// 固件只保留自己真正需要的字段，用于屏幕展示和执行器决策。
struct MeterStatus {
  unsigned long long totalTokens;
  float ratePerSec;
  String activeModel;
  bool isGenerating;
  bool valid;
};

// 持久化保存到 EEPROM 的设备配置。
//
// 设计原因：
// 1. 使用定长字符数组，便于 EEPROM 直接按结构体读写。
// 2. 使用 magic 字段识别配置是否有效，避免把脏数据当成真配置。
struct DeviceConfig {
  char magic[8];
  char wifiSsid[33];
  char wifiPassword[65];
  char serverHost[64];
  uint16_t serverPort;
  char statusPath[64];
};

// 配网页运行状态。
//
// 这些状态不是“业务配置”，而是运行时状态，用来让 AP 配网页在
// loop() 中以非阻塞方式持续工作。
struct PortalState {
  bool configPortalMode;
  bool wifiConnectPending;
  bool wifiConnectFailed;
  unsigned long wifiConnectStartedAt;
  String scannedSsids[MAX_SSID_OPTIONS];
  int scannedSsidCount;
};

// 机械计度器和红灯反馈的运行状态。
//
// 关键设计：
// token 增量不会立刻变成连续物理动作，而是先变成“待执行脉冲队列”，
// 再按安全节拍逐个释放，防止线圈和齿轮机构被暴力驱动。
struct ActuatorState {
  unsigned long pulseStartedAt;
  unsigned long pulseEndedAt;
  unsigned long ledToggledAt;
  unsigned long long lastSeenTotalTokens;
  unsigned long long tokenRemainder;
  unsigned long pendingPulses;
  bool hasSeenFirstTotal;
  bool pulseActive;
  bool pulsePolarityHigh;
  bool ledState;
};

// 主循环调度用的时间状态。
// 这些值决定何时轮询服务端、何时刷新 LCD、何时触发重启。
struct RuntimeState {
  unsigned long lastPollAt;
  unsigned long lastLcdRefreshAt;
  unsigned long lastWifiRetryAt;
  unsigned long pendingRestartAt;
};
