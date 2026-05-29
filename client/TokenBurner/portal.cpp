#include "portal.h"

#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>

#include "config_store.h"

namespace {

// 配网页 HTTP 服务实例。
ESP8266WebServer configServer(80);

// 路由回调函数签名固定，无法直接传参，所以这里用模块级指针保存
// 当前正在操作的配置和状态对象。
DeviceConfig* activeConfig = nullptr;
PortalState* activePortalState = nullptr;
unsigned long* activePendingRestartAt = nullptr;

void scanSsids() {
  // 每次重扫前先清空旧结果，避免旧列表和新列表混在一起。
  activePortalState->scannedSsidCount = 0;
  int found = WiFi.scanNetworks();
  if (found <= 0) {
    // 扫描不到并不代表错误，周围没有可见热点时页面会提示用户重试。
    return;
  }

  for (int i = 0; i < found && activePortalState->scannedSsidCount < MAX_SSID_OPTIONS; ++i) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) {
      // 跳过空 SSID，避免在下拉框里出现无意义项。
      continue;
    }
    activePortalState->scannedSsids[activePortalState->scannedSsidCount++] = ssid;
  }

  WiFi.scanDelete();
}

String htmlEscape(const String& input) {
  String output = input;
  output.replace("&", "&amp;");
  output.replace("<", "&lt;");
  output.replace(">", "&gt;");
  output.replace("\"", "&quot;");
  output.replace("'", "&#39;");
  return output;
}

String buildConfigPage() {
  const bool staConnected = WiFi.status() == WL_CONNECTED;
  const String prefix = staConnected ? recommendedHostPrefix() : "";
  const String hostValue = strlen(activeConfig->serverHost) > 0 ? String(activeConfig->serverHost) : prefix;
  const String pathValue = strlen(activeConfig->statusPath) > 0 ? String(activeConfig->statusPath) : String(DEFAULT_STATUS_PATH);

  String html;
  html.reserve(5000);
  html += "<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>";
  if (activePortalState->wifiConnectPending) {
    // Wi-Fi 正在连接时自动刷新页面，让用户看到状态变化。
    html += "<meta http-equiv='refresh' content='";
    html += String(CONFIG_PAGE_REFRESH_MS / 1000);
    html += "'>";
  }
  html += "<title>TokenBurner 配置</title><style>"
          "body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;padding:20px;max-width:760px;margin:auto;background:#111;color:#eee;}"
          "h1,h2{margin:0 0 12px;}section{background:#1b1b1b;border:1px solid #333;border-radius:12px;padding:16px;margin:16px 0;}"
          "label{display:block;margin:12px 0 6px;}input,select{width:100%;padding:10px;border-radius:8px;border:1px solid #555;background:#0f0f0f;color:#fff;box-sizing:border-box;}"
          "button,a.btn{display:inline-block;padding:10px 14px;border-radius:8px;border:0;background:#d92f2f;color:#fff;text-decoration:none;margin-top:12px;cursor:pointer;}"
          ".muted{color:#aaa;font-size:14px;}.ok{color:#7ad97a;}.warn{color:#ffcc66;}.err{color:#ff7a7a;}code{background:#000;padding:2px 6px;border-radius:6px;}"
          "</style></head><body>";
  html += "<h1>TokenBurner 配置</h1>";
  html += "<p class='muted'>先配置 Wi-Fi，连上后再根据实际子网信息填写服务端地址。</p>";

  html += "<section><h2>1. Wi-Fi</h2>";
  if (activePortalState->wifiConnectPending) {
    html += "<p class='warn'>正在连接 Wi-Fi，请稍候，页面会自动刷新。</p>";
  } else if (activePortalState->wifiConnectFailed) {
    html += "<p class='err'>Wi-Fi 连接失败，请检查密码后重试。</p>";
  } else if (staConnected) {
    html += "<p class='ok'>已连接到 <strong>";
    html += htmlEscape(String(activeConfig->wifiSsid));
    html += "</strong></p>";
  } else {
    html += "<p class='muted'>请选择附近 Wi-Fi 并输入密码。</p>";
  }

  html += "<form method='post' action='/save-wifi'><label>SSID</label><select name='ssid'>";
  if (activePortalState->scannedSsidCount == 0) {
    html += "<option value=''>未扫描到，请刷新</option>";
  }
  for (int i = 0; i < activePortalState->scannedSsidCount; ++i) {
    const String candidate = activePortalState->scannedSsids[i];
    const String selected = (String(activeConfig->wifiSsid) == candidate) ? " selected" : "";
    html += "<option value='";
    html += htmlEscape(candidate);
    html += "'";
    html += selected;
    html += ">";
    html += htmlEscape(candidate);
    html += "</option>";
  }
  // 当前做法会回填上一次保存的密码，方便反复调试。
  // 如果后续要偏安全，可改成不回填。
  html += "</select><label>密码</label><input type='password' name='password' value='";
  html += htmlEscape(String(activeConfig->wifiPassword));
  html += "' placeholder='请输入 Wi-Fi 密码'><div><button type='submit'>保存并连接</button> ";
  html += "<a class='btn' href='/rescan'>重新扫描 SSID</a></div></form></section>";

  html += "<section><h2>2. 服务端</h2>";
  if (!staConnected) {
    html += "<p class='muted'>连上 Wi-Fi 后，这里会自动显示实际网段建议。</p>";
  } else {
    html += "<p class='ok'>自动检测完成：设备 IP <code>";
    html += htmlEscape(ipToString(WiFi.localIP()));
    html += "</code>，子网掩码 <code>";
    html += htmlEscape(ipToString(WiFi.subnetMask()));
    html += "</code>，网关 <code>";
    html += htmlEscape(ipToString(WiFi.gatewayIP()));
    html += "</code></p>";
    html += "<p class='muted'>推荐前缀：<code>";
    html += htmlEscape(prefix);
    html += "</code>。你可以直接填写完整 IP 或主机名，不会锁死前三段。</p>";
    html += "<form method='post' action='/save-server'><label>服务端主机</label><input name='server_host' value='";
    html += htmlEscape(hostValue);
    html += "' placeholder='例如 192.168.31.20'><label>端口</label><input name='server_port' value='";
    html += String(activeConfig->serverPort > 0 ? activeConfig->serverPort : DEFAULT_SERVER_PORT);
    html += "' inputmode='numeric'><label>状态路径</label><input name='status_path' value='";
    html += htmlEscape(pathValue);
    html += "' placeholder='/api/meter/status'><button type='submit'>保存并重启</button></form>";
    if (hasServerConfig(*activeConfig)) {
      // 把最终拼好的完整地址回显出来，方便用户肉眼检查 host / port / path。
      html += "<p class='muted'>当前地址：<code>";
      html += htmlEscape(buildMeterStatusUrl(*activeConfig));
      html += "</code></p>";
    }
  }
  html += "</section></body></html>";
  return html;
}

void handleConfigRoot() {
  configServer.send(200, "text/html; charset=utf-8", buildConfigPage());
}

void handleSaveWifi() {
  const String ssid = configServer.arg("ssid");
  const String password = configServer.arg("password");

  // 先清零再写入，避免新字符串比旧字符串短时尾部残留旧内容。
  memset(activeConfig->wifiSsid, 0, sizeof(activeConfig->wifiSsid));
  memset(activeConfig->wifiPassword, 0, sizeof(activeConfig->wifiPassword));
  ssid.toCharArray(activeConfig->wifiSsid, sizeof(activeConfig->wifiSsid));
  password.toCharArray(activeConfig->wifiPassword, sizeof(activeConfig->wifiPassword));
  saveDeviceConfig(*activeConfig);

  // 在配置模式下连接外部 Wi-Fi 时，保留 AP，避免用户刚提交表单就“失联”。
  beginStationConnect(*activeConfig, *activePortalState, true);

  configServer.sendHeader("Location", "/", true);
  configServer.send(302, "text/plain", "");
}

void handleSaveServer() {
  String host = configServer.arg("server_host");
  String path = configServer.arg("status_path");
  const String port = configServer.arg("server_port");

  // 去掉用户手输或粘贴时可能带上的前后空格。
  host.trim();
  path.trim();

  if (host.length() == 0) {
    configServer.send(400, "text/plain; charset=utf-8", "server_host 不能为空");
    return;
  }

  if (path.length() == 0) {
    path = DEFAULT_STATUS_PATH;
  }
  if (!path.startsWith("/")) {
    // 用户只输入 api/meter/status 时，自动补成标准路径格式。
    path = "/" + path;
  }

  memset(activeConfig->serverHost, 0, sizeof(activeConfig->serverHost));
  memset(activeConfig->statusPath, 0, sizeof(activeConfig->statusPath));
  host.toCharArray(activeConfig->serverHost, sizeof(activeConfig->serverHost));
  path.toCharArray(activeConfig->statusPath, sizeof(activeConfig->statusPath));

  const int parsedPort = port.toInt();
  // 端口不是合法数字时，自动回退到默认端口。
  activeConfig->serverPort = parsedPort > 0 ? parsedPort : DEFAULT_SERVER_PORT;
  saveDeviceConfig(*activeConfig);

  const String body =
      "<!doctype html><html><head><meta charset='utf-8'>"
      "<meta http-equiv='refresh' content='2;url=/'>"
      "<title>配置已保存</title></head><body>"
      "<h2>配置已保存</h2><p>设备 2 秒后重启并进入运行模式。</p></body></html>";
  configServer.send(200, "text/html; charset=utf-8", body);
  *activePendingRestartAt = millis() + 2000;
}

void handleRescan() {
  // 用户主动触发重新扫描，通常是因为 AP 启动后周围网络环境又变化了。
  scanSsids();
  configServer.sendHeader("Location", "/", true);
  configServer.send(302, "text/plain", "");
}

void setupConfigRoutes() {
  configServer.on("/", HTTP_GET, handleConfigRoot);
  configServer.on("/save-wifi", HTTP_POST, handleSaveWifi);
  configServer.on("/save-server", HTTP_POST, handleSaveServer);
  configServer.on("/rescan", HTTP_GET, handleRescan);
}

}  // namespace

void startConfigPortal(DeviceConfig& config, PortalState& portalState, unsigned long& pendingRestartAt) {
  activeConfig = &config;
  activePortalState = &portalState;
  activePendingRestartAt = &pendingRestartAt;

  portalState.configPortalMode = true;
  portalState.wifiConnectPending = false;
  portalState.wifiConnectFailed = false;
  portalState.wifiConnectStartedAt = 0;

  // 配置模式需要同时具备：
  // 1. 一个本地 AP，供手机 / 电脑直接接入
  // 2. 一个 STA，供设备尝试接入用户选中的 Wi-Fi
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(CONFIG_AP_SSID);
  scanSsids();
  setupConfigRoutes();
  configServer.begin();
}

void serviceConfigPortal(PortalState& portalState) {
  configServer.handleClient();

  if (!portalState.wifiConnectPending) {
    // 没有待完成的联网动作时，只需要继续响应 HTTP 页面请求。
    return;
  }

  const wl_status_t status = WiFi.status();
  if (status == WL_CONNECTED) {
    // 一旦连上 Wi-Fi，就让页面进入“已连上，可填写 Server”的状态。
    portalState.wifiConnectPending = false;
    portalState.wifiConnectFailed = false;
    return;
  }

  if (millis() - portalState.wifiConnectStartedAt >= WIFI_CONNECT_TIMEOUT_MS) {
    // 超时后主动断开，避免 ESP8266 长时间卡在错误连接态。
    WiFi.disconnect();
    portalState.wifiConnectPending = false;
    portalState.wifiConnectFailed = true;
  }
}

void beginStationConnect(const DeviceConfig& config, PortalState& portalState, bool keepApEnabled) {
  if (!hasWifiConfig(config)) {
    return;
  }

  // 配网页模式下保留 AP；正常运行模式下只启用 STA。
  WiFi.mode(keepApEnabled ? WIFI_AP_STA : WIFI_STA);
  WiFi.begin(config.wifiSsid, config.wifiPassword);
  portalState.wifiConnectStartedAt = millis();
  portalState.wifiConnectPending = true;
  portalState.wifiConnectFailed = false;
}
