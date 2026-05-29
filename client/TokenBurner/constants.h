#pragma once

#include <Arduino.h>

// NodeMCU 原型机的硬件引脚映射。
constexpr uint8_t PIN_L298N_IN1 = D5;
constexpr uint8_t PIN_L298N_IN2 = D6;
constexpr uint8_t PIN_PANEL_LED = D7;

// 首次配置或网络异常恢复时，设备暴露出来的临时热点名称。
constexpr char CONFIG_AP_SSID[] = "TokenBurner-Setup";

// EEPROM 中保存的配置签名。
// 用这个签名来区分“真实配置”和“空白 / 随机闪存内容”。
constexpr char CONFIG_MAGIC[] = "TBURN1";

// 为设备配置预留的 EEPROM 容量。
constexpr size_t EEPROM_BYTES = 512;

// 当用户还没有在配置页里填写服务端信息时使用的默认值。
constexpr uint16_t DEFAULT_SERVER_PORT = 8000;
constexpr char DEFAULT_STATUS_PATH[] = "/api/meter/status";

// 主循环相关的时间参数。
// 这些值决定了轮询频率、LCD 刷新频率和 Wi-Fi 重试节奏。
constexpr unsigned long POLL_INTERVAL_MS = 500;
constexpr unsigned long LCD_REFRESH_INTERVAL_MS = 250;
constexpr unsigned long WIFI_RETRY_INTERVAL_MS = 5000;
constexpr unsigned long WIFI_CONNECT_TIMEOUT_MS = 20000;
constexpr unsigned long CONFIG_PAGE_REFRESH_MS = 3000;

// 机械执行器驱动参数。
// 线圈只能短脉冲上电，而且两次脉冲之间必须留足间隔，
// 否则 L298N 和电能表内部线圈都可能过热。
constexpr unsigned long PULSE_ON_MS = 35;
constexpr unsigned long PULSE_GAP_MS = 220;
constexpr unsigned long TOKENS_PER_PULSE = 1000;

// 配网页里最多显示多少个 SSID。
// 限制数量是为了避免在 Wi-Fi 环境很复杂时占用过多内存。
constexpr int MAX_SSID_OPTIONS = 20;
