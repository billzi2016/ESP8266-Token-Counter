// TokenBurner.ino 故意保持很薄。
//
// Arduino 规定主入口必须是同名 .ino 文件，但真正的业务逻辑已经拆到
// 独立模块里。这样后面继续扩功能时，不会重新退化成一个几百行的巨型文件。

#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>

#include "actuators.h"
#include "config_store.h"
#include "constants.h"
#include "display.h"
#include "meter_api.h"
#include "portal.h"
#include "types.h"

LiquidCrystal_I2C lcd(0x27, 20, 4);
WiFiClient wifiClient;

DeviceConfig deviceConfig = {};
MeterStatus currentStatus = {0, 0.0f, "", false, false};
PortalState portalState = {false, false, false, 0, {}, 0};
ActuatorState actuatorState = {0, 0, 0, 0, 0, 0, false, false, false, false};
RuntimeState runtimeState = {0, 0, 0, 0};

// 进入首次配置 / 故障恢复模式。
// 进入这个模式前先清掉当前运行态，避免旧的“生成中”状态误导用户。
void enterConfigPortal() {
  // 这里不主动清掉历史累计值，因为那是服务端给的全局事实；
  // 但必须把“当前状态是否有效”置为 false，让界面切到配置态而不是继续显示旧数据。
  currentStatus.valid = false;
  currentStatus.isGenerating = false;
  startConfigPortal(deviceConfig, portalState, runtimeState.pendingRestartAt);
}

// 使用已保存的 Wi-Fi 配置进入正常 STA 联网模式。
void connectWifi() {
  if (!hasWifiConfig(deviceConfig)) {
    enterConfigPortal();
    return;
  }

  // LCD 直接展示目标 SSID，方便用户确认当前设备正在尝试连接哪个网络。
  showBootMessage(lcd, "WiFi 正在连接", String(deviceConfig.wifiSsid));
  beginStationConnect(deviceConfig, portalState, false);
}

void setup() {
  // 先把执行器引脚拉到安全态，再初始化显示和网络，避免上电瞬间误触发线圈。
  initializeActuators();
  Wire.begin(D2, D1);
  initializeDisplay(lcd);
  showBootMessage(lcd, "TokenBurner 启动", "正在读取配置");

  EEPROM.begin(EEPROM_BYTES);
  loadDeviceConfig(deviceConfig);

  if (!hasWifiConfig(deviceConfig)) {
    // 没有 Wi-Fi 配置就直接进入配网模式。
    enterConfigPortal();
    return;
  }

  WiFi.mode(WIFI_STA);
  connectWifi();

  unsigned long startedAt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startedAt < WIFI_CONNECT_TIMEOUT_MS) {
    // 启动阶段允许短暂阻塞等待网络，方便快速判断是直接运行还是切到配网页。
    // 这里还没有进入正常计量循环，所以短暂阻塞不会影响机械动作节拍。
    delay(250);
  }

  if (WiFi.status() != WL_CONNECTED) {
    enterConfigPortal();
    return;
  }

  if (!hasServerConfig(deviceConfig)) {
    // 就算 Wi-Fi 可用，只要服务端地址还没配置，也不能进入正常计量流程。
    enterConfigPortal();
  }
}

void loop() {
  if (runtimeState.pendingRestartAt > 0 && millis() >= runtimeState.pendingRestartAt) {
    // 配网页保存完成后通过延迟重启收口，给浏览器保留短暂的成功提示时间。
    ESP.restart();
  }

  if (portalState.configPortalMode) {
    // 配置模式下仍然保持 LED 和 LCD 刷新，但不再轮询服务端。
    serviceConfigPortal(portalState);
    serviceLed(actuatorState, currentStatus);
    if (millis() - runtimeState.lastLcdRefreshAt >= LCD_REFRESH_INTERVAL_MS) {
      runtimeState.lastLcdRefreshAt = millis();
      refreshDisplay(lcd, deviceConfig, portalState, currentStatus, actuatorState);
    }
    return;
  }

  if (WiFi.status() != WL_CONNECTED) {
    unsigned long now = millis();
    if (now - runtimeState.lastWifiRetryAt >= WIFI_RETRY_INTERVAL_MS) {
      // 运行期掉线后做轻量重连，不立刻切回配网页。
      // 这样可以避免因为路由器瞬时抖动，设备就频繁退回配置模式。
      runtimeState.lastWifiRetryAt = now;
      connectWifi();
    }
  } else {
    unsigned long now = millis();
    if (now - runtimeState.lastPollAt >= POLL_INTERVAL_MS) {
      runtimeState.lastPollAt = now;
      MeterStatus nextStatus = currentStatus;
      if (fetchMeterStatus(wifiClient, deviceConfig, nextStatus)) {
        // 只有拿到有效状态后才更新机械脉冲队列，避免因为坏包导致跳数错误。
        // 这里先整体更新状态，再根据新的累计 token 计算本轮增量。
        currentStatus = nextStatus;
        updatePulseQueue(actuatorState, currentStatus.totalTokens);
      } else {
        // 请求失败时不乱改总量，只把 valid 置为 false，让界面切到错误提示页。
        currentStatus.valid = false;
      }
    }
  }

  servicePulseQueue(actuatorState);
  serviceLed(actuatorState, currentStatus);

  if (millis() - runtimeState.lastLcdRefreshAt >= LCD_REFRESH_INTERVAL_MS) {
    runtimeState.lastLcdRefreshAt = millis();
    refreshDisplay(lcd, deviceConfig, portalState, currentStatus, actuatorState);
  }
}
