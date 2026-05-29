#include "display.h"

#include <ESP8266WiFi.h>

#include "config_store.h"

namespace {

String fitTo20(const String& input) {
  String output = input;
  if (output.length() > 20) {
    // LCD 2004 每行只能显示 20 个字符，超出就截断。
    output = output.substring(0, 20);
  }
  while (output.length() < 20) {
    // 不足 20 个字符时补空格，避免上一帧残留字符留在屏幕上。
    output += " ";
  }
  return output;
}

String formatNumber(unsigned long long value) {
  if (value == 0) {
    return "0";
  }

  String raw = "";
  unsigned long long working = value;
  while (working > 0) {
    const char digit = '0' + (working % 10);
    raw = String(digit) + raw;
    working /= 10;
  }

  String formatted = "";
  const int digits = raw.length();
  for (int i = 0; i < digits; ++i) {
    formatted += raw[i];
    const int remaining = digits - i - 1;
    if (remaining > 0 && remaining % 3 == 0) {
      formatted += ",";
    }
  }
  return formatted;
}

}  // namespace

void initializeDisplay(LiquidCrystal_I2C& lcd) {
  lcd.init();
  lcd.backlight();
  lcd.clear();
}

void showBootMessage(LiquidCrystal_I2C& lcd, const String& line1, const String& line2) {
  // 每次显示启动 / 过渡信息前先清屏，避免旧内容残留在后两行。
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(fitTo20(line1));
  lcd.setCursor(0, 1);
  lcd.print(fitTo20(line2));
}

void refreshDisplay(
    LiquidCrystal_I2C& lcd,
    const DeviceConfig& config,
    const PortalState& portalState,
    const MeterStatus& meterStatus,
    const ActuatorState& actuatorState) {
  lcd.setCursor(0, 0);

  if (portalState.configPortalMode) {
    // 配置模式下，LCD 主要承担“指导用户进入网页配置”的职责。
    lcd.print(fitTo20("热点: TokenBurner"));
    lcd.setCursor(0, 1);
    lcd.print(fitTo20("打开 192.168.4.1"));
    lcd.setCursor(0, 2);
    if (portalState.wifiConnectPending) {
      lcd.print(fitTo20("正在自动检测..."));
    } else if (WiFi.status() == WL_CONNECTED) {
      // 连上外部网络后，把真实网段前缀直接显示在屏幕上，方便用户填写服务地址。
      lcd.print(fitTo20("前缀: " + recommendedHostPrefix()));
    } else if (portalState.wifiConnectFailed) {
      lcd.print(fitTo20("WiFi 连接失败"));
    } else {
      lcd.print(fitTo20("选择 SSID 并保存"));
    }
    lcd.setCursor(0, 3);
    if (WiFi.status() == WL_CONNECTED) {
      lcd.print(fitTo20(ipToString(WiFi.localIP())));
    } else {
      lcd.print(fitTo20(WiFi.softAPIP().toString()));
    }
    return;
  }

  if (WiFi.status() != WL_CONNECTED) {
    // 正常运行模式下，如果 Wi-Fi 掉线，就优先显示网络恢复状态。
    lcd.print(fitTo20("WiFi 已离线"));
    lcd.setCursor(0, 1);
    lcd.print(fitTo20(String("SSID: ") + config.wifiSsid));
    lcd.setCursor(0, 2);
    lcd.print(fitTo20("正在重连..."));
    lcd.setCursor(0, 3);
    lcd.print(fitTo20("等待网络恢复"));
    return;
  }

  if (!hasServerConfig(config)) {
    // Wi-Fi 已经连上，但服务端地址还没配置完，此时提醒用户回配网页补配置。
    lcd.print(fitTo20("服务端未配置"));
    lcd.setCursor(0, 1);
    lcd.print(fitTo20("请打开配置页"));
    lcd.setCursor(0, 2);
    lcd.print(fitTo20("IP: " + ipToString(WiFi.localIP())));
    lcd.setCursor(0, 3);
    lcd.print(fitTo20("缺少状态地址"));
    return;
  }

  if (!meterStatus.valid) {
    // API 不可用时，把当前请求地址打出来，方便现场排障。
    lcd.print(fitTo20("API 不可达"));
    lcd.setCursor(0, 1);
    lcd.print(fitTo20(buildMeterStatusUrl(config)));
    lcd.setCursor(0, 2);
    lcd.print(fitTo20("待跳: " + String(actuatorState.pendingPulses)));
    lcd.setCursor(0, 3);
    lcd.print(fitTo20("等待服务响应"));
    return;
  }

  // 正常运行态下四行分别展示：
  // 1. 累计 token
  // 2. 当前速率
  // 3. 当前模型
  // 4. 当前是否处于持续生成状态
  lcd.print(fitTo20("总量: " + formatNumber(meterStatus.totalTokens)));
  lcd.setCursor(0, 1);
  lcd.print(fitTo20("速率: " + String(static_cast<int>(meterStatus.ratePerSec)) + " t/s"));
  lcd.setCursor(0, 2);
  lcd.print(fitTo20("模型: " + meterStatus.activeModel));
  lcd.setCursor(0, 3);
  lcd.print(fitTo20(meterStatus.isGenerating ? ">>> 正在燃烧 >>>" : "空闲 / 队列就绪"));
}
