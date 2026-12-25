# 基于多 MCU 协同的智能家居环境监测网关

三块板分工：F407 采集控制、ESP32-S3 联网、F103ZET6 做 LVGL 屏幕。
另有一份 PC 模拟器，用于在电脑上预览 F103 界面，不接硬件。

## 一、三板分工与当前功能

### F407 采集控制板（FreeRTOS）

工程：`F407采集控制_FreeRTOS/`，Keil 工程在 `Project.uvprojx`。

- 采集：光敏电阻（光照 %）、MPU6050（倾角，相对上电姿态）、DHT11（温度 0.1℃ / 湿度 %）。
- 本地输出：OLED 三页（主页 / 姿态 / 参数），短按 KEY 进选页、旋转编码器切页，正常模式旋转调报警温度阈值。
- 控制：高温或倾斜超阈报警驱动外接无源蜂鸣器（PA8/TIM1_CH1，经板图 Q1 驱动路径；实物 BUZZER1 未焊）；长按 KEY 1s 切换静音。
- 通信：USART1（PA9=TX、PA10=RX）与 F103 交换 `$HELLO/$ACK/$ENV/$MUTE`。
- 参数掉电保存：内部 Flash 双扇区轮换，报警阈值和静音状态上电恢复。
- 当前状态：MPU6050、DHT11 已实测正常；光敏未接时上报光照 100%。

### ESP32-S3 网络协处理器（Arduino）

源码：`ESP32S3_Gateway/ESP32S3_Gateway.ino`（本仓库内）。
烧录/调试：当前用原生 USB（`USB Mode=Hardware CDC and JTAG`、`USB CDC On Boot=Enabled`，日志也从该口出，`sketch.yaml` 已固定）；右侧 CH340C 也可烧录，但需把 `USB CDC On Boot` 改 Disabled，`Serial` 才走 UART0。核心版本 `esp32:esp32@3.3.12`，依赖 ArduinoJson 7.x。

- WiFi 连路由，SNTP 对时（ntp.aliyun.com）。WiFi 名称/密码与目标城市经纬度已脱敏，烧录前在 `ESP32S3_Gateway.ino` 用户配置区自行填写。
- Open-Meteo 拉当前天气（温度/湿度/天气码/日出日落）和未来 4 天预报；空气质量 API 拉 us_aqi。
- 与 F103 握手后按帧发 `$TIME/$WEATHER/$FORECAST/$AQI/$WIFI`，每 5 秒一轮。
- 本地网页：浏览器打开 S3 的 IP，深色卡片显示时间天气/AQI/预报/握手状态，`/api` 返回 JSON，5 秒刷新；STA 连不上时自动开热点 `ENV-GW`（192.168.4.1）兜底。
- 网页只显示 S3 真实持有的室外气象数据，未取到的显示 `--`；室内采集（温湿度/光照）由 F407 负责，不在网页显示。
- 原则：握手成功才发数据帧；API 没取到真实值不发对应帧，F103 侧保持 `--`，不放假数据。

### F103ZET6 屏幕板（LVGL 8.3）

工程：`F103屏幕板_LVGL环境网关/USER/LCD.uvprojx`，标准库。

- 串口分工：USART3（PB10=TX、PB11=RX）接 S3；USART2（PA2=TX、PA3=RX）接 F407；USART1（PA9/PA10）留给板载 CH340K 烧录调试。三路波特率均 9600。
- 三页界面：
  - 主页：时间/日期/城市与当前温度/天气与高低温/AQI/日出日落/昼夜背景/底部温湿光三张卡/静音按钮/WiFi 与链路状态。左滑进历史页，右滑进预报页。
  - 历史页：SD 卡整点记录的温湿度曲线，左右滑都能回主页。
  - 预报页：未来 4 天天气，左右滑都能回主页。
- 数据源分离：顶部城市温度等室外气象由 S3 的 `$WEATHER` 写，底部温/湿/光三格由 F407 的 `$ENV` 写，两路互不覆盖。
- 背景图外置 SD 卡（`S:bg.bin` / `S:bgnight.bin`），按日出日落自动切昼夜；中文字库常驻 Flash。
- SD 卡：整点把当前温湿度写 `0:HISTORY.CSV`，历史曲线只读卡里的真实记录，读不到显示空。
- 串口接收为环形缓冲，F407 和 S3 两路各自独立，主循环慢时不丢帧。

### PC 模拟器

目录：`PC模拟器_lvgl_pc_sim/`，界面代码与 F103 的 `UI/` 同步，用演示数据驱动，仅用于看布局和交互。
`使用说明.md` 有构建步骤。修改界面后需两端同步。

## 二、接线

| 连接 | 引脚 |
|---|---|
| F407 ↔ F103 | F407 PA9(TX) ↔ F103 PA3(RX)，F407 PA10(RX) ↔ F103 PA2(TX) |
| F103 ↔ S3 | F103 PB10(TX) ↔ S3 GPIO18(RX)，F103 PB11(RX) ↔ S3 GPIO17(TX) |
| 电源 | 三板共地 |

注意交叉接 TX/RX，波特率统一 9600 8N1。

## 三、通信协议

完整定义见 `通信协议_F407_F103.md`，S3 ↔ F103 的帧格式见 `ESP32S3_Gateway.ino` 头部注释。要点：

- 帧格式 `$内容*\r\n`，ASCII 文本，无校验。
- F407 ↔ F103：`$HELLO` 握手、`$ACK` 应答、`$ENV,light,temp10,tilt,buzz,mute,humi,dhtTemp` 上报、`$MUTE,0/1` 静音控制。
- S3 → F103：`$TIME`、`$WEATHER`、`$FORECAST`、`$AQI`、`$WIFI`。
- 握手前不发数据；掉线超时后对应数据位显示 `--`。

## 四、烧录

| 板 | 文件 | 烧录工具 |
|---|---|---|
| F103 | `F103屏幕板_LVGL环境网关/OBJ/LCD.hex` | 板载 CH340K（USART1） |
| F407 | `F407采集控制_FreeRTOS/Objects/Project.hex` | 板载下载口 |
| S3 | `ESP32S3_Gateway/ESP32S3_Gateway.ino` | Arduino IDE；`sketch.yaml` 已固定原生 USB 的 CDC 选项（日志在该口）；若改用右侧 CH340C，需把 `USB CDC On Boot` 改 Disabled |
| SD 卡 | `F103屏幕板_LVGL环境网关/SD卡资源/BG.BIN`、`bgnight.bin` 拷到卡根目录 | 读卡器 |

背景图文件名注意：F103 用小写 `S:bg.bin` / `S:bgnight.bin` 读取，FATFS 短名大小写无关，拷贝时保持这两个名字即可。

## 五、待办与未接入项

- 手机网页控制 F407 设备开关：链路方案未定（S3 直连 F407，还是经 F103 转发），控制项未定。F407 侧协议已具备 `$MUTE` 控制，风扇/模式帧已移除。
- 小智 AI 语音：与现有 Arduino 网关固件是两条互斥路线（小智是 ESP-IDF 整套固件，会顶替 S3）。若要做，倾向用另一块 S3 跑小智、通过串口/HTTP 与网关通信，不推倒现有链路。
- F407 光敏电阻未接，当前上报光照 100%；接上后才有真实光照值。
- 新 hex 烧录后需实机验证：S3 串口环形缓冲改动后的 AQI 刷新、历史页/预报页左右滑返回手感。

## 六、目录说明

```
基于多 MCU 协同的智能家居环境监测网关/
├── F103屏幕板_LVGL环境网关/    F103 工程 + SD卡资源
├── F407采集控制_FreeRTOS/      F407 工程
├── PC模拟器_lvgl_pc_sim/       界面预览模拟器
├── ESP32环境搭建/              ESP32 core 离线安装包与下载脚本（装环境用，非运行依赖）
├── 界面素材/                   背景插画原图（生成 BG.BIN 的素材）
├── 资料/                       F103 蓝板、TFT 屏参考资料与例程
├── 通信协议_F407_F103.md       协议定义
├── F407接线图.png              现行固件接线图（外接蜂鸣器接 PA8）
├── _归档/                      历史编译日志、代码备份、界面截图（按原路径展平命名）
└── README.md                   本文件
```
