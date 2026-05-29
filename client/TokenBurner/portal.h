#pragma once

#include "types.h"

// 启动配置门户。
// 这个函数会打开 AP、扫描周围 SSID，并在设备自带的 HTTP 服务上暴露配置页。
void startConfigPortal(DeviceConfig& config, PortalState& portalState, unsigned long& pendingRestartAt);

// 以非阻塞方式驱动配置门户。
// 它负责三件事：
// 1. 处理进入设备的 HTTP 请求
// 2. 跟进配网页触发的 Wi-Fi 连接过程
// 3. 检测连接超时并更新失败状态
void serviceConfigPortal(PortalState& portalState);

// 使用当前配置去连接 Wi-Fi。
// keepApEnabled 为 true 时，设备会保持 AP 和 STA 并存，方便用户在配网页里
// 一边连外部网络，一边继续通过热点访问设备页面。
void beginStationConnect(const DeviceConfig& config, PortalState& portalState, bool keepApEnabled);
