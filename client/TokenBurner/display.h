#pragma once

#include <LiquidCrystal_I2C.h>

#include "types.h"

// 启动时初始化 LCD。
void initializeDisplay(LiquidCrystal_I2C& lcd);

// 渲染简短的启动 / 过渡提示。
void showBootMessage(LiquidCrystal_I2C& lcd, const String& line1, const String& line2);

// 根据当前系统状态刷新 LCD。
//
// 特意把所有显示文案集中在这里，避免主流程代码里到处混着业务逻辑和 UI 字符串。
void refreshDisplay(
    LiquidCrystal_I2C& lcd,
    const DeviceConfig& config,
    const PortalState& portalState,
    const MeterStatus& meterStatus,
    const ActuatorState& actuatorState);
