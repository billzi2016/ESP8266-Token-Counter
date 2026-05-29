# Client 说明

`client/` 放 Arduino ESP8266 固件。

按照 Arduino 工程的目录要求，主文件放在：

`client/TokenBurner/TokenBurner.ino`

现在固件已经按模块拆开，不再把所有逻辑堆在一个 `.ino` 里。

## 当前目录结构

```text
client/TokenBurner
├── TokenBurner.ino
├── constants.h
├── types.h
├── config_store.h
├── config_store.cpp
├── portal.h
├── portal.cpp
├── meter_api.h
├── meter_api.cpp
├── actuators.h
├── actuators.cpp
├── display.h
└── display.cpp
```

## 各文件职责

- `TokenBurner.ino`
  只保留主入口、启动流程和主循环调度
- `constants.h`
  放引脚、超时、脉冲和默认路径等常量
- `types.h`
  放配置结构、运行状态结构、执行器状态结构
- `config_store.*`
  放 EEPROM 配置加载、保存、默认值和 URL / 子网辅助函数
- `portal.*`
  放 AP 配网页、SSID 扫描、Wi-Fi 提交、Server 提交
- `meter_api.*`
  放 `/api/meter/status` 请求与 JSON 解析
- `actuators.*`
  放 L298N 脉冲队列和面板红灯逻辑
- `display.*`
  放 LCD 2004 渲染逻辑

## 注释策略

这版代码已经补成“模块级 + 关键函数级”的详尽注释，重点解释：

- 为什么要把逻辑拆模块
- 为什么配置页和运行态要分开
- 为什么线圈必须脉冲驱动且必须拉低
- 为什么 token 要先进队列再释放物理动作
- 为什么子网前缀只能在连上 Wi-Fi 之后再推断

## 当前固件做了什么

- 连接指定 Wi-Fi
- 轮询 `server` 的 `/api/meter/status`
- 解析总 token、速率、模型和生成状态
- 把 token 增量换算成待执行脉冲队列
- 交替控制 `L298N IN1/IN2`
- 根据速率控制红灯闪烁
- 在 LCD 2004 上显示运行状态

## 需要的 Arduino 库

- `ESP8266WiFi`
- `ESP8266HTTPClient`
- `ArduinoJson`
- `Wire`
- `LiquidCrystal_I2C`

## 首次配置方式

这版不再要求你在源码里手填：

- `WIFI_SSID`
- `WIFI_PASSWORD`
- `METER_STATUS_URL`

改成首次启动后由设备自己开 AP 配网页。

### 配置流程

1. 烧录后启动设备
2. 手机或电脑连接 `TokenBurner-Setup`
3. 打开 `192.168.4.1`
4. 在页面里选择附近扫描到的 SSID，并填写密码
5. 设备连接成功后，会显示实际 `localIP`、`subnetMask`、`gatewayIP`
6. 页面根据真实网段给出 `Server Host` 推荐前缀
7. 用户继续手动填写完整 Server 地址、端口和路径
8. 保存后设备重启，进入正常轮询模式

### Server 地址填写逻辑

这里不再让用户直接写完整 `METER_STATUS_URL` 常量。

页面拆成三个字段：

- `Server Host`
- `Port`
- `Status Path`

其中：

- `Server Host` 会根据设备连接后的真实子网动态给出推荐前缀
- 但不会锁死前三段，用户可以直接改成完整 IP 或主机名
- `Port` 默认 `8000`
- `Status Path` 默认 `/api/meter/status`

## 默认引脚

- `D5`：L298N `IN1`
- `D6`：L298N `IN2`
- `D7`：面板红灯
- `D2`：I2C `SDA`
- `D1`：I2C `SCL`

后面如果你要改成 ESP32，我们再单独调一版引脚和库。
