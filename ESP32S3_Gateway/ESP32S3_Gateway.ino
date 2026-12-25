/*
 * ESP32-S3 环境网关 - 握手版 v2.0
 * ---------------------------------------------------------------
 * 板子：ESP32-S3-N16R8（16MB Flash + 8MB OPI PSRAM）
 * 烧录/调试：Arduino IDE 板卡选项（sketch.yaml 已固定 FQBN）：
 *   USB Mode = Hardware CDC and JTAG
 *   USB CDC On Boot = Enabled
 *   Flash Size = 16MB (128Mb)，PSRAM = OPI PSRAM
 *   原生 USB 口对应 "USB 串行设备 (COMx)"，本工程 Serial 日志直接从这个口出来；
 *   若改用右侧 CH340C 口：需把 USB CDC On Boot 改回 Disabled（Serial 才走 UART0），
 *   或把日志改发 Serial0；否则 CH340C 口看不到应用日志。
 * 功能：握手确认 -> WiFi/SNTP/天气/AQI -> UART 发帧给 F103ZET6
 *       同局域网浏览器访问 S3 的 IP 看真实数据；STA 连不上时开 AP 兜底
 *
 * 依赖库：ArduinoJson 7.x；WiFi / WebServer / HTTPClient / time 核心自带
 *
 * 网页：STA 模式串口打印 IP，手机/电脑连同一 WiFi 后浏览器打开该 IP
 *       AP  模式连 "ENV-GW" 热点后打开 192.168.4.1
 *       /api 返回 JSON，页面每 5 秒刷新一次；未取到的数据一律 --
 *
 * 握手协议（先确认再传数据，没确认 F103 一律显示 --）：
 *   F103 -> S3 : $HELLO*        F103 每 1 秒发一次，直到收到 ACK
 *   S3  -> F103: $ACK*          S3 收到 HELLO 才回，之后才开始发数据帧
 *   F103 超过 3 秒没发 HELLO，S3 判定掉线停发
 *
 * 数据帧（S3 -> F103，9600bps，\r\n 结尾，仅握手成功后发）：
 *   $TIME,年,月,日,时,分,秒,星期*     星期 0=周日..6=周六
 *   $WEATHER,温度,湿度,天气码,最高,最低,日出,日落*
 *   $AQI,us_aqi*                      空气质量指数（Open-Meteo）
 *   $WIFI,状态,IP*
 *   $FORECAST,码,高,低,码,高,低,...*   未来 4 天预报（今天之后）
 *
 * 接线：ESP32 GPIO17(TX) -> F103 PB11(USART3 RX)
 *       ESP32 GPIO18(RX) <- F103 PB10(USART3 TX)   握手需要这两根线
 *       两边必须共地，电平都是 3.3V，9600 8N1
 *       注意：F103 的 PA9/PA10 是 USART1（板载 CH340K 烧录调试口），不要接 S3
 * ---------------------------------------------------------------
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <time.h>

// ==================== 用户配置区 ====================
// 烧录前请自行填写：WiFi 名称、密码、目标城市经纬度
const char* WIFI_SSID = "";
const char* WIFI_PASS = "";
const char* LAT = "";
const char* LON = "";
const char* TZ  = "Asia%2FShanghai";

const char* NTP_SERVER = "ntp.aliyun.com";
const long  GMT_OFFSET_SEC = 8 * 3600;
const int   DAYLIGHT_OFFSET_SEC = 0;

#define F103_TX_PIN 17
#define F103_RX_PIN 18
#define F103_BAUD   9600
HardwareSerial F103Serial(1);

const unsigned long TIME_INTERVAL_MS    = 1000;
const unsigned long WEATHER_INTERVAL_MS = 600000;  // 天气 API 10 分钟
const unsigned long AQI_INTERVAL_MS     = 600000;  // AQI API 10 分钟
const unsigned long SEND_INTERVAL_MS    = 5000;    // 数据帧 5 秒成套重发
const unsigned long HELLO_TIMEOUT_MS    = 3000;    // 3 秒没收到 HELLO 判掉线

// ==================== 状态 ====================
unsigned long lastTime = 0;
unsigned long lastWeather = 0;
unsigned long lastAqi = 0;
unsigned long lastSend = 0;
unsigned long lastHello = 0;
bool timeReady = false;
bool peerReady = false;        // 是否已完成握手（收到 F103 的 HELLO）
bool weatherReady = false;     // 天气 API 是否取到真实数据，没取到不发 WEATHER 帧

struct Weather {
  int temp = 0, hum = 0, code = 0, high = 0, low = 0;
  String sunrise = "--:--", sunset = "--:--";
} weather;
int aqi = -1;                  // -1 = 尚未取得

// 未来 4 天预报：索引 0..3 = 明天..第4天
struct ForecastDay {
  int code = 0, high = 0, low = 0;
} fc[4];
bool forecastReady = false;

// ==================== 工具函数 ====================
String hhmm(const String& iso) {
  return iso.length() >= 16 ? iso.substring(11, 16) : String("--:--");
}

// -------------------- 握手：读 F103 发来的帧 --------------------
void pollHello() {
  while (F103Serial.available()) {
    String line = F103Serial.readStringUntil('\n');
    line.trim();
    if (line == "$HELLO*") {
      lastHello = millis();
      if (!peerReady) {
        peerReady = true;
        Serial.println("握手成功: 收到 F103 HELLO，开始发数据");
      }
      F103Serial.println("$ACK*");   // 确认，F103 收到后才显示数据
    }
  }
  /* F103 掉线（断电/重启间隙）：停止发数据，等它重新 HELLO */
  if (peerReady && millis() - lastHello > HELLO_TIMEOUT_MS) {
    peerReady = false;
    Serial.println("F103 掉线，暂停发帧");
  }
}

// -------------------- SNTP 对时 --------------------
void syncTime() {
  Serial.print("SNTP 对时中");
  configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
  struct tm tm;
  int retry = 0;
  while (!getLocalTime(&tm) && retry++ < 30) {
    delay(500);
    Serial.print(".");
  }
  timeReady = getLocalTime(&tm);
  Serial.println(timeReady ? " 成功" : " 失败（将重试）");
}

// -------------------- HTTP 工具 --------------------
// 天气和 AQI 共用一套 HTTP 流程，JSON 解析交给各自的 parse 回调
void httpGet(const String& url, const char* tag, void (*parse)(JsonDocument&)) {
  if (WiFi.status() != WL_CONNECTED) return;
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.begin(client, url);
  int code = http.GET();
  if (code == 200) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getString());
    if (!err) parse(doc);
    else Serial.printf("%s JSON 解析失败\n", tag);
  } else {
    Serial.printf("%s HTTP 失败: %d\n", tag, code);
  }
  http.end();
}

// -------------------- 天气 --------------------
void parseWeather(JsonDocument& doc) {
  weatherReady = true;
  weather.temp = (int)round(doc["current"]["temperature_2m"] | 0.0f);
  weather.hum  = doc["current"]["relative_humidity_2m"] | 0;
  weather.code = doc["current"]["weather_code"] | 0;
  weather.high = (int)round(doc["daily"]["temperature_2m_max"][0] | 0.0f);
  weather.low  = (int)round(doc["daily"]["temperature_2m_min"][0] | 0.0f);
  weather.sunrise = hhmm(doc["daily"]["sunrise"][0] | "");
  weather.sunset  = hhmm(doc["daily"]["sunset"][0] | "");
  // 未来 4 天（index 1..4），今天 index 0 已在当前天气里
  JsonArray dc = doc["daily"]["weather_code"];
  JsonArray dh = doc["daily"]["temperature_2m_max"];
  JsonArray dl = doc["daily"]["temperature_2m_min"];
  if (dc.size() >= 5 && dh.size() >= 5 && dl.size() >= 5) {
    for (int i = 0; i < 4; i++) {
      fc[i].code = dc[i + 1] | 0;
      fc[i].high = (int)round(dh[i + 1] | 0.0f);
      fc[i].low  = (int)round(dl[i + 1] | 0.0f);
    }
    forecastReady = true;
  }
  Serial.printf("天气: %d°C 湿度%d%% 码%d 高%d 低%d 日出%s 日落%s\n",
                weather.temp, weather.hum, weather.code, weather.high,
                weather.low, weather.sunrise.c_str(), weather.sunset.c_str());
}

void fetchWeather() {
  String url = "https://api.open-meteo.com/v1/forecast?latitude=";
  url += LAT; url += "&longitude="; url += LON;
  url += "&current=temperature_2m,relative_humidity_2m,weather_code";
  url += "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset";
  url += "&timezone="; url += TZ; url += "&forecast_days=5";
  httpGet(url, "天气", parseWeather);
}

// -------------------- 空气质量 AQI --------------------
void parseAqi(JsonDocument& doc) {
  aqi = doc["current"]["us_aqi"] | -1;
  Serial.printf("AQI: %d\n", aqi);
}

void fetchAqi() {
  String url = "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=";
  url += LAT; url += "&longitude="; url += LON;
  url += "&current=us_aqi&timezone="; url += TZ;
  httpGet(url, "AQI", parseAqi);
}

// -------------------- 发帧给 F103（仅握手成功后）--------------------
void sendTimeFrame() {
  struct tm tm;
  if (!getLocalTime(&tm)) return;
  char buf[64];
  snprintf(buf, sizeof(buf), "$TIME,%04d,%02d,%02d,%02d,%02d,%02d,%d*",
           tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
           tm.tm_hour, tm.tm_min, tm.tm_sec, tm.tm_wday);
  F103Serial.println(buf);
}

void sendWeatherFrame() {
  if (!weatherReady) return;   // 没取到真实天气就不发，F103 保持 --
  char buf[128];
  snprintf(buf, sizeof(buf), "$WEATHER,%d,%d,%d,%d,%d,%s,%s*",
           weather.temp, weather.hum, weather.code, weather.high,
           weather.low, weather.sunrise.c_str(), weather.sunset.c_str());
  F103Serial.println(buf);
}

void sendForecastFrame() {
  if (!forecastReady) return;
  char buf[128];
  snprintf(buf, sizeof(buf), "$FORECAST,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d*",
           fc[0].code, fc[0].high, fc[0].low,
           fc[1].code, fc[1].high, fc[1].low,
           fc[2].code, fc[2].high, fc[2].low,
           fc[3].code, fc[3].high, fc[3].low);
  F103Serial.println(buf);
}

void sendAqiFrame() {
  if (aqi < 0) return;
  char buf[32];
  snprintf(buf, sizeof(buf), "$AQI,%d*", aqi);
  F103Serial.println(buf);
}

void sendWifiFrame() {
  char buf[80];
  snprintf(buf, sizeof(buf), "$WIFI,%d,%s*",
           (int)(WiFi.status() == WL_CONNECTED),
           WiFi.localIP().toString().c_str());
  F103Serial.println(buf);
}

// 数据帧成套重发：握手成功后每 5 秒一轮，F103 随时上电都能补全
void sendDataFrames() {
  // F103 串口是单帧缓冲：一帧收到后主循环没读走前，后续帧会被中断整个丢弃。
  // 每帧之间留 100ms，保证它有时间取走并清零（实测连发会隔帧丢 WEATHER/WIFI）。
  if (timeReady) sendTimeFrame();
  delay(100);
  sendWeatherFrame();
  delay(100);
  sendForecastFrame();
  delay(100);
  sendAqiFrame();
  delay(100);
  sendWifiFrame();
}

// ==================== 本地网页 ====================
WebServer server(80);
bool apMode = false;          // STA 连不上时开 AP 兜底

// WMO 天气码 -> 中文，与 F103 屏幕一致
String wxName(int code) {
  if (code == 0) return "晴";
  if (code == 1 || code == 2) return "多云";
  if (code == 3) return "阴";
  if (code == 45 || code == 48) return "雾";
  if (code >= 51 && code <= 57) return "小雨";
  if (code >= 61 && code <= 67) return "中雨";
  if (code >= 71 && code <= 77) return "雪";
  if (code >= 80 && code <= 82) return "大雨";
  if (code >= 95) return "雷阵雨";
  return "未知";
}

// JSON 接口：只输出 S3 真实取到的值，没取到一律 "--"（与屏幕一致）
void handleApi() {
  JsonDocument doc;
  static const char* wd[] = {"日", "一", "二", "三", "四", "五", "六"};
  struct tm tm;
  bool haveTime = timeReady && getLocalTime(&tm);

  if (haveTime) {
    char buf[48];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
             tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
             tm.tm_hour, tm.tm_min, tm.tm_sec);
    doc["time"] = buf;
    doc["week"] = wd[tm.tm_wday];
  } else {
    doc["time"] = "--";
    doc["week"] = "--";
  }

  if (weatherReady) {
    doc["temp"] = weather.temp;
    doc["wx"] = wxName(weather.code);
    doc["hum"] = weather.hum;
    doc["high"] = weather.high;
    doc["low"] = weather.low;
    doc["sunrise"] = weather.sunrise;
    doc["sunset"] = weather.sunset;
  } else {
    doc["temp"] = "--"; doc["wx"] = "--"; doc["hum"] = "--";
    doc["high"] = "--"; doc["low"] = "--";
    doc["sunrise"] = "--:--"; doc["sunset"] = "--:--";
  }

  if (aqi >= 0) doc["aqi"] = aqi;
  else doc["aqi"] = "--";

  JsonArray fa = doc["forecast"].to<JsonArray>();
  for (int i = 0; i < 4; i++) {
    JsonObject o = fa.add<JsonObject>();
    o["day"] = haveTime ? (String("周") + wd[(tm.tm_wday + i + 1) % 7]) : String("--");
    if (forecastReady) {
      o["wx"] = wxName(fc[i].code);
      o["high"] = fc[i].high;
      o["low"] = fc[i].low;
    } else {
      o["wx"] = "--"; o["high"] = "--"; o["low"] = "--";
    }
  }

  bool wifiOn = (WiFi.status() == WL_CONNECTED);
  doc["wifi"] = wifiOn ? "已连接" : "未连接";
  doc["ip"] = wifiOn ? WiFi.localIP().toString() : String("--");
  doc["peer"] = peerReady ? "已握手" : "未握手";
  doc["mode"] = apMode ? "AP" : "STA";

  String out;
  serializeJson(doc, out);
  server.send(200, "application/json; charset=utf-8", out);
}

const char PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>环境网关</title>
<style>
:root{--bg:#0b1a2b;--card:#16283a;--line:#2a3f52;--txt:#e8f2f7;--sub:#90a4ae;--orange:#ffb74d;--cyan:#4dd0e1}
*{box-sizing:border-box;margin:0;padding:0}
body{background:linear-gradient(160deg,#0b1a2b,#122b40);color:var(--txt);font-family:-apple-system,"Microsoft YaHei",sans-serif;min-height:100vh;padding:18px}
.wrap{max-width:560px;margin:0 auto}
header{display:flex;justify-content:space-between;align-items:baseline;margin-bottom:16px}
h1{font-size:20px;font-weight:600;letter-spacing:1px}
.loc{color:var(--sub);font-size:13px}
.clock{font-size:30px;font-weight:300;font-variant-numeric:tabular-nums;letter-spacing:2px}
.week{color:var(--cyan);font-size:15px;margin-left:8px}
.card{background:rgba(22,40,58,.85);border:1px solid var(--line);border-radius:14px;padding:16px 18px;margin-top:14px}
.now{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:12px}
.temp{font-size:56px;font-weight:300;color:var(--orange);line-height:1;font-variant-numeric:tabular-nums}
.temp small{font-size:22px;vertical-align:top}
.wx{font-size:18px;color:var(--cyan)}
.meta{color:var(--sub);font-size:13px;margin-top:8px;line-height:1.9}
.meta b{color:var(--txt);font-weight:500}
.aqi{display:flex;justify-content:space-between;align-items:center}
.aqi .v{font-size:26px;font-weight:500}
h2{font-size:14px;color:var(--sub);font-weight:500;margin-bottom:12px}
.fc{display:grid;grid-template-columns:repeat(4,1fr);gap:8px}
.fc .d{background:rgba(11,26,43,.6);border-radius:10px;padding:10px 4px;text-align:center}
.fc .d .day{font-size:13px;color:var(--sub)}
.fc .d .w{font-size:12px;color:var(--cyan);margin:6px 0}
.fc .d .t{font-size:13px;font-variant-numeric:tabular-nums}
.fc .d .t span{color:var(--orange)}
.fc .d .t i{color:var(--sub);font-style:normal}
footer{color:var(--sub);font-size:12px;line-height:1.9;margin-top:16px;text-align:center}
footer b{color:var(--cyan);font-weight:500}
.dot{display:inline-block;width:7px;height:7px;border-radius:50%;background:var(--sub);margin-right:5px}
.dot.on{background:#4caf50}
</style>
</head>
<body>
<div class="wrap">
  <header><h1>环境网关</h1><span class="loc">室外气象</span></header>
  <div><span class="clock" id="time">--:--:--</span><span class="week" id="week">周--</span></div>

  <div class="card">
    <div class="now">
      <div class="temp"><span id="temp">--</span><small>°C</small></div>
      <div><div class="wx" id="wx">--</div><div class="meta">湿度 <b id="hum">--</b>%</div></div>
    </div>
    <div class="meta">
      今日 <b id="high">--</b>° / <b id="low">--</b>°
      &nbsp;·&nbsp; 日出 <b id="sunrise">--:--</b> 日落 <b id="sunset">--:--</b>
    </div>
  </div>

  <div class="card aqi"><span>空气质量 AQI（US）</span><span class="v" id="aqi">--</span></div>

  <div class="card">
    <h2>未来 4 天</h2>
    <div class="fc" id="fc"></div>
  </div>

  <footer>
    <div><span class="dot" id="wifiDot"></span>WiFi <b id="wifi">--</b> &nbsp;·&nbsp; <b id="ip">--</b> &nbsp;·&nbsp; <span id="mode">--</span> 模式</div>
    <div>F103 握手 <b id="peer">--</b></div>
    <div>数据来源：Open-Meteo（室外）；室内采集由 F407 负责，不在本页显示</div>
  </footer>
</div>
<script>
function set(id,v){document.getElementById(id).textContent=v}
async function refresh(){
  try{
    const r=await fetch('/api',{cache:'no-store'});
    const d=await r.json();
    set('time',d.time); set('week','周'+d.week);
    set('temp',d.temp); set('wx',d.wx); set('hum',d.hum);
    set('high',d.high); set('low',d.low);
    set('sunrise',d.sunrise); set('sunset',d.sunset);
    set('aqi',d.aqi);
    const fc=document.getElementById('fc');
    fc.innerHTML=d.forecast.map(x=>
      '<div class="d"><div class="day">'+x.day+'</div>'+
      '<div class="w">'+x.wx+'</div>'+
      '<div class="t"><span>'+x.high+'°</span> <i>/ '+x.low+'°</i></div></div>'
    ).join('');
    set('wifi',d.wifi); set('ip',d.ip); set('mode',d.mode); set('peer',d.peer);
    document.getElementById('wifiDot').className='dot'+(d.wifi==='已连接'?' on':'');
  }catch(e){}
}
refresh();
setInterval(refresh,5000);
</script>
</body>
</html>
)rawliteral";

void handleRoot() {
  server.send_P(200, "text/html; charset=utf-8", PAGE);
}

// ==================== 初始化 ====================
void setup() {
  Serial.begin(115200);
  F103Serial.begin(F103_BAUD, SERIAL_8N1, F103_RX_PIN, F103_TX_PIN);
  delay(100);

  Serial.println("=== ESP32-S3 环境网关 握手版 ===");
  Serial.printf("Flash: %d MB, PSRAM: %d MB\n",
                ESP.getFlashChipSize() / 1024 / 1024,
                ESP.getPsramSize() / 1024 / 1024);

  // 脱敏检查：未填写 WiFi/坐标时提示并停住，避免无配置运行
  if (strlen(WIFI_SSID) == 0 || strlen(WIFI_PASS) == 0 || strlen(LAT) == 0 || strlen(LON) == 0) {
    Serial.println("请先在用户配置区填写 WIFI_SSID / WIFI_PASS / LAT / LON");
    for (;;) delay(1000);
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("连接 WiFi");
  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry++ < 30) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(" 已连接: " + WiFi.localIP().toString());
    syncTime();
    fetchWeather();
    fetchAqi();
  } else {
    /* STA 连不上就开 AP，保证现场一定能打开网页（此时无外网，气象数据为 --） */
    Serial.println(" 失败，开 AP 热点 ENV-GW");
    WiFi.mode(WIFI_AP);
    WiFi.softAP("ENV-GW");
    apMode = true;
    Serial.println(" AP 地址: 192.168.4.1");
  }

  server.on("/", handleRoot);
  server.on("/api", handleApi);
  server.begin();
  Serial.println("网页服务已启动");
  Serial.println("等待 F103 握手 ($HELLO)...");
}

// ==================== 主循环 ====================
void loop() {
  unsigned long now = millis();
  server.handleClient();   // 网页请求
  pollHello();             // 处理握手 / 掉线检测

  // WiFi 断线重连（AP 模式跳过）
  if (!apMode && WiFi.status() != WL_CONNECTED) {
    static unsigned long lastRetry = 0;
    if (now - lastRetry > 10000) {
      lastRetry = now;
      WiFi.reconnect();
      if (WiFi.status() == WL_CONNECTED && !timeReady) syncTime();
    }
  }

  // 周期拉 API（与握手无关，提前备好缓存数据）
  if (WiFi.status() == WL_CONNECTED) {
    if (now - lastWeather >= WEATHER_INTERVAL_MS) { lastWeather = now; fetchWeather(); }
    if (now - lastAqi >= AQI_INTERVAL_MS)         { lastAqi = now; fetchAqi(); }
  }

  // 只有握手成功才发数据帧
  if (peerReady && now - lastSend >= SEND_INTERVAL_MS) {
    lastSend = now;
    sendDataFrames();
  }

  delay(20);
}
