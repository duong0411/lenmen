/*
 * LenMen ESP32 — Chip 888 — đèn sưởi lên men
 * OLED 1.3" SH1106: SDA=21 SCL=22 | DHT11=4 | Relay=27 | pH=34
 *
 * AUTO: T < heatMin → BẬT sưởi | T >= heatMax → TẮT | giữa giữ nguyên
 * Ngưỡng heatMin/heatMax chỉnh từ App (MQTT), lưu EEPROM
 *
 * Portal WiFi: scan ổn định (retry + AP_STA + tắt sleep)
 */

#define USE_OLED   1
#define USE_MQTT   1
#define USE_PORTAL 1
#define OLED_IS_SH1106 1
#define RELAY_ACTIVE_LOW 0

#include <Arduino.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include "esp_system.h"
#include <WiFi.h>
#include <WebServer.h>
#include <EEPROM.h>
#include "DHT.h"

#if USE_OLED
#include <Wire.h>
#include <Adafruit_GFX.h>
#if OLED_IS_SH1106
#include <Adafruit_SH110X.h>
#else
#include <Adafruit_SSD1306.h>
#endif
#endif

#if USE_MQTT
#include <WebSocketsClient.h>
#include <MQTTPubSubClient.h>
#endif

static const int PIN_SDA = 21, PIN_SCL = 22, PIN_DHT = 4, PIN_RELAY = 27, PIN_PH = 34, PIN_BOOT = 0;

#if RELAY_ACTIVE_LOW
static const int RELAY_ON = LOW, RELAY_OFF = HIGH;
#else
static const int RELAY_ON = HIGH, RELAY_OFF = LOW;
#endif

static float heatMin = 26.0f;
static float heatMax = 32.0f;

static const char *AP_SSID = "LenMen_ESP32";
static const char *CHIP_ID = "888";
static const char *MQTT_HOST = "mqtt.duynguyen.io.vn";
static const int MQTT_PORT = 443;
static const char *MQTT_PATH = "/mqtt";

static const char *DEV_TEMP = "888_temp_livingroom";
static const char *DEV_HUMI = "888_humi_living_room";
static const char *DEV_LED  = "888_led1";
static const char *DEV_MODE = "888_fan_livingroom";
static const char *DEV_PH   = "888_ph_ferment";
static const char *DEV_HMIN = "888_heat_min";
static const char *DEV_HMAX = "888_heat_max";

#define EEPROM_SIZE 512
#define MAX_WIFI 5
#define EE_WIFI_BASE 0
#define EE_HEAT_MAGIC 400
#define EE_HEAT_MIN 404
#define EE_HEAT_MAX 408
#define HEAT_MAGIC 0xA5A5A5A5UL

#define OLED_W 128
#define OLED_H 64
#define OLED_I2C_HZ 100000UL
#define AP_CHANNEL 6

struct WifiEntry { char ssid[32]; char pass[32]; };

DHT dht(PIN_DHT, DHT11);
WifiEntry wifiList[MAX_WIFI];
int wifiCount = 0;
WebServer *server = nullptr;

#if USE_OLED
#if OLED_IS_SH1106
Adafruit_SH1106G *oled = nullptr;
#else
Adafruit_SSD1306 *oled = nullptr;
#endif
bool oledOk = false, oledBusy = false;
#endif

#if USE_MQTT
WebSocketsClient *ws = nullptr;
MQTTPubSubClient *mqtt = nullptr;
bool mqttInited = false;
#endif

bool portal = false, autoMode = true, lampOn = false;
float tC = NAN, hP = NAN, pH = NAN;
bool tryWifi = false, tryBegan = false;
char trySsid[33], tryPass[65];
uint32_t tryStart = 0;
uint32_t tTele = 0, tCtrl = 0, tOled = 0, tHb = 0, tMqtt = 0, tWifi = 0;
int wifiFail = 0;
IPAddress apIP(192, 168, 4, 1);

static void logLine(const char *s) { Serial.println(s); Serial.flush(); }
static void setLamp(bool on, bool doPub);
static void publishHeatRange();

static void clampHeatRange() {
  if (heatMin < 5) heatMin = 5;
  if (heatMax > 45) heatMax = 45;
  if (heatMin > heatMax - 0.5f) heatMin = heatMax - 0.5f;
}

static void saveHeatRange() {
  clampHeatRange();
  EEPROM.begin(EEPROM_SIZE);
  uint32_t magic = HEAT_MAGIC;
  EEPROM.put(EE_HEAT_MAGIC, magic);
  EEPROM.put(EE_HEAT_MIN, heatMin);
  EEPROM.put(EE_HEAT_MAX, heatMax);
  EEPROM.commit();
  EEPROM.end();
  Serial.printf("Saved heatMin=%.1f heatMax=%.1f\n", heatMin, heatMax);
}

static void loadHeatRange() {
  EEPROM.begin(EEPROM_SIZE);
  uint32_t magic = 0;
  EEPROM.get(EE_HEAT_MAGIC, magic);
  if (magic == HEAT_MAGIC) {
    EEPROM.get(EE_HEAT_MIN, heatMin);
    EEPROM.get(EE_HEAT_MAX, heatMax);
  } else {
    heatMin = 26.0f;
    heatMax = 32.0f;
  }
  EEPROM.end();
  clampHeatRange();
  Serial.printf("Heat range %.1f .. %.1f C\n", heatMin, heatMax);
}

static void setHeatRange(float mn, float mx, bool save) {
  heatMin = mn;
  heatMax = mx;
  clampHeatRange();
  if (save) saveHeatRange();
  publishHeatRange();
#if USE_OLED
  // refresh next loop
#endif
}

#if USE_OLED
static void oledHeaderBar(const char *title, const char *badge) {
  oled->fillRect(0, 0, OLED_W, 12, 1);
  oled->setTextColor(0);
  oled->setTextSize(1);
  oled->setCursor(2, 2);
  oled->print(title);
  if (badge && badge[0]) {
    int16_t x1, y1; uint16_t w, h;
    oled->getTextBounds(badge, 0, 0, &x1, &y1, &w, &h);
    oled->setCursor(OLED_W - (int)w - 3, 2);
    oled->print(badge);
  }
  oled->setTextColor(1);
}

static void oledShowStatus() {
  if (!oledOk || !oled || oledBusy) return;
  char buf[28];
  oled->clearDisplay();
  oled->setTextWrap(false);
  oled->cp437(true);

  if (portal) {
    oledHeaderBar("LenMen WiFi", "PORTAL");
    oled->setCursor(2, 16); oled->print(F("AP: LenMen_ESP32"));
    oled->setCursor(2, 26); oled->print(F("IP: 192.168.4.1"));
    snprintf(buf, sizeof(buf), "Clients: %d", WiFi.softAPgetStationNum());
    oled->setCursor(2, 36); oled->print(buf);
    if (tryWifi) {
      snprintf(buf, sizeof(buf), "Thu: %.14s", trySsid);
      oled->setCursor(2, 48); oled->print(buf);
    } else {
      oled->setCursor(2, 48); oled->print(F("Quet WiFi tren web"));
    }
    oled->drawFastHLine(0, 58, OLED_W, 1);
    oled->fillCircle(6, 61, 2, lampOn ? 1 : 0);
    if (!lampOn) oled->drawCircle(6, 61, 2, 1);
    oled->setCursor(12, 57);
    oled->print(lampOn ? F("SUOI BAT") : F("SUOI TAT"));
  } else {
    snprintf(buf, sizeof(buf), "LenMen #%s", CHIP_ID);
    oledHeaderBar(buf, autoMode ? "AUTO" : "MAN");

    char tStr[8], hStr[8];
    if (isnan(tC)) strcpy(tStr, "--.-"); else snprintf(tStr, sizeof(tStr), "%.1f", tC);
    if (isnan(hP)) strcpy(hStr, "--"); else snprintf(hStr, sizeof(hStr), "%.0f", hP);

    oled->setCursor(4, 14); oled->print(F("TEMP C"));
    oled->setTextSize(2); oled->setCursor(4, 24); oled->print(tStr);
    oled->setTextSize(1);
    oled->drawFastVLine(64, 14, 26, 1);
    oled->setCursor(70, 14); oled->print(F("HUMI %"));
    oled->setTextSize(2); oled->setCursor(70, 24); oled->print(hStr);
    oled->setTextSize(1);

    // Ngưỡng sưởi
    snprintf(buf, sizeof(buf), "Suoi: <%.0f BAT  >%.0f TAT", heatMin, heatMax);
    oled->setCursor(2, 44); oled->print(buf);

    oled->drawRoundRect(2, 54, 40, 10, 2, 1);
    oled->setCursor(5, 55);
    if (isnan(pH)) oled->print(F("pH--"));
    else { snprintf(buf, sizeof(buf), "pH%.1f", pH); oled->print(buf); }

    if (lampOn) {
      oled->fillRoundRect(46, 54, 80, 10, 2, 1);
      oled->setTextColor(0);
    } else {
      oled->drawRoundRect(46, 54, 80, 10, 2, 1);
    }
    oled->setCursor(50, 55);
    oled->print(lampOn ? F("DEN SUOI BAT") : F("DEN SUOI TAT"));
    oled->setTextColor(1);
  }
  oled->display();
}

static void oledShow(const char *a, const char *b = "", const char *c = "", const char *d = "") {
  if (!oledOk || !oled || oledBusy) return;
  oled->clearDisplay();
  oledHeaderBar("LenMen", "");
  oled->setTextColor(1);
  oled->setCursor(2, 18); oled->println(a);
  oled->setCursor(2, 28); oled->println(b);
  oled->setCursor(2, 38); oled->println(c);
  oled->setCursor(2, 48); oled->println(d);
  oled->display();
}

static bool oledInit() {
  Wire.begin(PIN_SDA, PIN_SCL);
  delay(50);
  Wire.setClock(OLED_I2C_HZ);
  Wire.setTimeOut(100);
  delay(200);
  bool found3c = false, found3d = false;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("I2C 0x%02X\n", a);
      if (a == 0x3C) found3c = true;
      if (a == 0x3D) found3d = true;
    }
  }
  uint8_t addr = found3c ? 0x3C : (found3d ? 0x3D : 0x3C);
#if OLED_IS_SH1106
  if (!oled) oled = new Adafruit_SH1106G(OLED_W, OLED_H, &Wire, -1);
  if (!oled->begin(addr, true)) { oledOk = false; return false; }
#else
  if (!oled) oled = new Adafruit_SSD1306(OLED_W, OLED_H, &Wire, -1);
  if (!oled->begin(SSD1306_SWITCHCAPVCC, addr)) { oledOk = false; return false; }
#endif
  oledOk = true;
  oled->setRotation(0);
  oled->invertDisplay(false);
  oledShow("OLED OK", "LenMen dang boot", "", "");
  return true;
}
#else
static void oledShowStatus() {}
static void oledShow(const char *, const char * = "", const char * = "", const char * = "") {}
#endif

static void saveWifi() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.put(EE_WIFI_BASE, wifiCount);
  int addr = EE_WIFI_BASE + sizeof(wifiCount);
  for (int i = 0; i < MAX_WIFI; i++) {
    EEPROM.put(addr, wifiList[i]);
    addr += sizeof(WifiEntry);
  }
  EEPROM.commit();
  EEPROM.end();
}

static void loadWifi() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(EE_WIFI_BASE, wifiCount);
  if (wifiCount < 0 || wifiCount > MAX_WIFI) wifiCount = 0;
  int addr = EE_WIFI_BASE + sizeof(wifiCount);
  for (int i = 0; i < MAX_WIFI; i++) {
    EEPROM.get(addr, wifiList[i]);
    addr += sizeof(WifiEntry);
  }
  EEPROM.end();
}

static void addWifi(const char *ssid, const char *pass) {
  for (int i = 0; i < wifiCount; i++) {
    if (strcmp(wifiList[i].ssid, ssid) == 0) {
      strncpy(wifiList[i].pass, pass, 31);
      wifiList[i].pass[31] = 0;
      saveWifi();
      return;
    }
  }
  if (wifiCount >= MAX_WIFI) {
    for (int i = 0; i < MAX_WIFI - 1; i++) wifiList[i] = wifiList[i + 1];
    wifiCount = MAX_WIFI - 1;
  }
  strncpy(wifiList[wifiCount].ssid, ssid, 31);
  strncpy(wifiList[wifiCount].pass, pass, 31);
  wifiList[wifiCount].ssid[31] = 0;
  wifiList[wifiCount].pass[31] = 0;
  wifiCount++;
  saveWifi();
}

static float readPh() {
  long sum = 0;
  for (int i = 0; i < 10; i++) { sum += analogRead(PIN_PH); delay(1); }
  float p = 3.5f * ((sum / 10.0f) * (3.3f / 1023.0f));
  if (p < 0) p = 0;
  if (p > 14) p = 14;
  return p;
}

static void setLamp(bool on, bool doPub) {
  lampOn = on;
  digitalWrite(PIN_RELAY, on ? RELAY_ON : RELAY_OFF);
  Serial.printf("HEAT %s GPIO%d=%d\n", on ? "ON" : "OFF", PIN_RELAY, on ? RELAY_ON : RELAY_OFF);
#if USE_MQTT
  if (doPub && mqtt && mqtt->isConnected()) {
    mqtt->publish(String("tele/") + DEV_LED + "/status",
                  String("{\"value\":\"") + (on ? "ON" : "OFF") + "\"}", false, 0);
  }
#else
  (void)doPub;
#endif
}

/** Quét WiFi ổn định: giữ SoftAP, tắt sleep, retry 3 lần */
static int scanWifiStable() {
  WiFi.setSleep(false);
  WiFi.mode(WIFI_AP_STA);
  delay(150);
  // Giữ portal sống trên kênh cố định
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID, NULL, AP_CHANNEL, false, 4);
  delay(250);

  int bestN = 0;
  for (int attempt = 1; attempt <= 3; attempt++) {
    Serial.printf("WiFi scan try %d...\n", attempt);
    WiFi.scanDelete();
    delay(50);
    // show_hidden=true, max_ms_per_chan=300
    int n = WiFi.scanNetworks(false, true, false, 300);
    Serial.printf("scan result n=%d\n", n);
    if (n > bestN) bestN = n;
    if (n > 0) return n;
    delay(400);
  }
  return bestN;
}

static void ensureSoftAP() {
  WiFi.setSleep(false);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  bool ok = WiFi.softAP(AP_SSID, NULL, AP_CHANNEL, false, 4);
  Serial.printf("softAP=%d ip=%s ch=%d\n", ok, WiFi.softAPIP().toString().c_str(), AP_CHANNEL);
}

static bool connectSavedWifi() {
  if (wifiCount <= 0) return false;
  logLine("WiFi: STA connect...");
  WiFi.setSleep(false);
  WiFi.mode(WIFI_STA);
  delay(200);
  WiFi.disconnect(false, true);
  delay(200);

#if USE_OLED
  oledBusy = true;
#endif
  int n = WiFi.scanNetworks(false, true, false, 300);
  int best = wifiCount - 1, bestRssi = -999;
  for (int i = 0; i < n; i++) {
    for (int w = 0; w < wifiCount; w++) {
      if (WiFi.SSID(i) == String(wifiList[w].ssid) && WiFi.RSSI(i) > bestRssi) {
        bestRssi = WiFi.RSSI(i);
        best = w;
      }
    }
  }
  if (n > 0) WiFi.scanDelete();
#if USE_OLED
  oledBusy = false;
#endif

  oledShow("WiFi...", wifiList[best].ssid, "Dang ket noi", "");
  WiFi.begin(wifiList[best].ssid, wifiList[best].pass);
  for (int i = 0; i < 40; i++) {
    if (WiFi.status() == WL_CONNECTED) {
      logLine("WiFi: OK");
      Serial.println(WiFi.localIP());
      oledShowStatus();
      return true;
    }
    delay(500);
    Serial.print('.');
    Serial.flush();
  }
  logLine("\nWiFi: FAIL");
  return false;
}

#if USE_MQTT
static void mqttPub(const char *dev, const String &payload) {
  if (!mqtt || !mqtt->isConnected()) return;
  mqtt->publish(String("tele/") + dev + "/status", payload, false, 0);
}

static void publishHeatRange() {
  mqttPub(DEV_HMIN, "{\"value\":" + String(heatMin, 1) + "}");
  mqttPub(DEV_HMAX, "{\"value\":" + String(heatMax, 1) + "}");
}

static void onCmd(const String &topic, const String &raw) {
  String cmd = raw;
  cmd.trim();
  Serial.printf("CMD %s=%s\n", topic.c_str(), cmd.c_str());

  if (topic.indexOf(DEV_LED) >= 0) {
    String u = cmd; u.toUpperCase();
    if (autoMode) {
      mqttPub(DEV_LED, String("{\"value\":\"") + (lampOn ? "ON" : "OFF") + "\"}");
      return;
    }
    setLamp(u == "ON", true);
  } else if (topic.indexOf(DEV_MODE) >= 0) {
    String u = cmd; u.toUpperCase();
    autoMode = !(u == "OFF" || u == "0" || u == "MANUAL");
    mqttPub(DEV_MODE, String("{\"value\":\"") + (autoMode ? "ON" : "OFF") + "\"}");
  } else if (topic.indexOf(DEV_HMIN) >= 0) {
    float v = cmd.toFloat();
    if (v > 0) setHeatRange(v, heatMax, true);
  } else if (topic.indexOf(DEV_HMAX) >= 0) {
    float v = cmd.toFloat();
    if (v > 0) setHeatRange(heatMin, v, true);
  }
}

static void mqttConnect() {
  if (!mqtt || !ws || mqtt->isConnected() || !ws->isConnected()) return;
  String id = String("LM") + String((uint32_t)ESP.getEfuseMac(), HEX);
  mqtt->setWill(String("tele/") + CHIP_ID + "/status", "offline", true, 1);
  if (!mqtt->connect(id, "", "")) { logLine("MQTT fail"); return; }
  logLine("MQTT OK");
  mqttPub(CHIP_ID, "online");
  publishHeatRange();

  mqtt->subscribe(String("cmnd/") + DEV_LED + "/POWER", [](const char *p, unsigned int n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i];
    onCmd(String("cmnd/") + DEV_LED, s);
  });
  delay(30);
  mqtt->subscribe(String("cmnd/") + DEV_MODE + "/POWER", [](const char *p, unsigned int n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i];
    onCmd(String("cmnd/") + DEV_MODE, s);
  });
  delay(30);
  mqtt->subscribe(String("cmnd/") + DEV_HMIN + "/VALUE", [](const char *p, unsigned int n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i];
    onCmd(String("cmnd/") + DEV_HMIN, s);
  });
  delay(30);
  mqtt->subscribe(String("cmnd/") + DEV_HMAX + "/VALUE", [](const char *p, unsigned int n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i];
    onCmd(String("cmnd/") + DEV_HMAX, s);
  });
  delay(30);
  mqtt->subscribe(String("cmnd/") + DEV_HMIN + "/POWER", [](const char *p, unsigned int n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i];
    onCmd(String("cmnd/") + DEV_HMIN, s);
  });
  delay(30);
  mqtt->subscribe(String("cmnd/") + DEV_HMAX + "/POWER", [](const char *p, unsigned int n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i];
    onCmd(String("cmnd/") + DEV_HMAX, s);
  });
}

static void initMqtt() {
  if (mqttInited) return;
  mqttInited = true;
  logLine("Init MQTT...");
  ws = new WebSocketsClient();
  mqtt = new MQTTPubSubClient();
  ws->beginSSL(MQTT_HOST, MQTT_PORT, MQTT_PATH);
  ws->setExtraHeaders("Sec-WebSocket-Protocol: mqtt");
  ws->setReconnectInterval(5000);
  mqtt->begin(*ws);
  mqtt->setTimeout(8000);
}
#else
static void publishHeatRange() {}
#endif

#if USE_PORTAL
static const char PAGE[] PROGMEM = R"HTML(
<!doctype html><html><head><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1">
<title>LenMen</title><style>
body{font-family:system-ui,sans-serif;background:#0a1a14;color:#e4f5ec;padding:16px;max-width:480px;margin:0 auto}
h2{margin:0 0 8px;font-size:1.4rem} .sub{opacity:.7;font-size:.85rem;margin-bottom:16px}
input,button{width:100%;padding:14px;margin:8px 0;box-sizing:border-box;border-radius:12px;border:0;font-size:1rem}
button{background:#2db88a;color:#0a1a14;font-weight:700}
button.sec{background:#1e3f32;color:#e4f5ec}
#list div{padding:12px;background:#122820;margin:6px 0;border-radius:10px;cursor:pointer}
#st{white-space:pre-wrap;font-size:.8rem;opacity:.85}
</style></head><body>
<h2>LenMen — Cau hinh WiFi</h2>
<p class="sub">Chip #888 · Den suoi len men</p>
<button class="sec" onclick="scan()">1. Quet mang WiFi</button>
<div id="list"></div>
<input id="ssid" placeholder="Ten WiFi (SSID)" autocomplete="off">
<input id="pass" type="password" placeholder="Mat khau WiFi">
<button onclick="go()">2. Ket noi & luu</button>
<pre id="st"></pre>
<script>
async function scan(){
  list.innerHTML='Dang quet (co the mat 5-15s)...';
  st.textContent='';
  try{
    const ctrl=new AbortController();
    const t=setTimeout(()=>ctrl.abort(),45000);
    const a=await (await fetch('/scan',{signal:ctrl.signal})).json();
    clearTimeout(t);
    list.innerHTML=a.length?a.map(x=>`<div onclick="ssid.value=${JSON.stringify(x.ssid)}"><b>${x.ssid}</b> · ${x.rssi} dBm</div>`).join(''):'Khong thay mang — bam Quet lai';
  }catch(e){list.innerHTML='Loi quet — bam Quet lai (doi SoftAP on dinh)';st.textContent=String(e)}
}
async function go(){
  st.textContent='Dang thu ket noi 20s...';
  const body='ssid='+encodeURIComponent(ssid.value)+'&pass='+encodeURIComponent(pass.value);
  try{
    const r=await (await fetch('/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body})).json();
    st.textContent=JSON.stringify(r,null,2);
  }catch(e){st.textContent=String(e)}
}
</script></body></html>
)HTML";

static void handleRoot() { server->send_P(200, "text/html", PAGE); }

static void handleScan() {
  logLine("Portal /scan");
#if USE_OLED
  oledBusy = true;
  oledShow("Dang quet WiFi", "5-15 giay...", "Giu SoftAP", "");
#endif
  int n = scanWifiStable();
  String j = "[";
  // Giới hạn 30 mạng, sort theo RSSI đơn giản bằng cách duyệt
  for (int i = 0; i < n && i < 30; i++) {
    if (i) j += ',';
    String s = WiFi.SSID(i);
    s.replace("\\", "\\\\");
    s.replace("\"", "\\\"");
    j += "{\"ssid\":\"" + s + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
  }
  if (n > 0) WiFi.scanDelete();
  j += "]";
  ensureSoftAP();
#if USE_OLED
  oledBusy = false;
  oledShowStatus();
#endif
  server->sendHeader("Access-Control-Allow-Origin", "*");
  server->sendHeader("Cache-Control", "no-store");
  server->send(200, "application/json", j);
  Serial.printf("scan json len=%d nets=%d\n", j.length(), n);
}

static void handleConnect() {
  String ssid = server->arg("ssid");
  String pass = server->arg("pass");
  ssid.trim();
  if (!ssid.length()) {
    server->send(200, "application/json", "{\"ok\":false,\"msg\":\"thieu ssid\"}");
    return;
  }
  if (tryWifi) {
    server->send(200, "application/json", "{\"ok\":false,\"msg\":\"dang thu\"}");
    return;
  }
  strncpy(trySsid, ssid.c_str(), 32);
  strncpy(tryPass, pass.c_str(), 64);
  trySsid[32] = 0; tryPass[64] = 0;
  tryWifi = true; tryBegan = false; tryStart = millis();
  server->send(200, "application/json", "{\"ok\":true,\"msg\":\"trying 25s\"}");
}

static void portalTryLoop() {
  if (!tryWifi) return;
  if (!tryBegan) {
    tryBegan = true;
    oledShowStatus();
    logLine("Portal try WiFi...");
    WiFi.setSleep(false);
    WiFi.mode(WIFI_AP_STA);
    delay(200);
    ensureSoftAP();
    delay(100);
    WiFi.begin(trySsid, tryPass);
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    addWifi(trySsid, tryPass);
    oledShow("WiFi OK", WiFi.localIP().toString().c_str(), "Restart...", "");
    tryWifi = false;
    delay(1500);
    ESP.restart();
    return;
  }
  if (millis() - tryStart > 25000UL) {
    logLine("Portal WiFi timeout");
    WiFi.disconnect(false, false);
    delay(100);
    WiFi.mode(WIFI_AP);
    delay(150);
    ensureSoftAP();
    tryWifi = false; tryBegan = false;
    oledShowStatus();
  }
}

static void startPortal() {
  portal = true;
  tryWifi = false;
  logLine("Start SoftAP portal");
  WiFi.persistent(false);
  WiFi.setSleep(false);
  WiFi.disconnect(false, true);
  delay(200);
  // Tránh WIFI_OFF hoàn toàn (dễ làm radio “đơ” trên một số board)
  WiFi.mode(WIFI_AP);
  delay(300);
  ensureSoftAP();
  delay(200);

  if (!server) server = new WebServer(80);
  server->on("/", handleRoot);
  server->on("/scan", HTTP_GET, handleScan);
  server->on("/connect", HTTP_POST, handleConnect);
  server->onNotFound([]() {
    server->sendHeader("Location", "http://192.168.4.1/", true);
    server->send(302, "text/plain", "");
  });
  server->begin();
  oledShowStatus();
  logLine("Mo WiFi LenMen_ESP32 -> http://192.168.4.1");
}
#endif

static void autoCtrl() {
  if (!autoMode || isnan(tC)) return;
  // Dưới ngưỡng dưới → bật sưởi; trên ngưỡng trên → tắt
  if (tC < heatMin) {
    if (!lampOn) setLamp(true, true);
  } else if (tC >= heatMax) {
    if (lampOn) setLamp(false, true);
  }
}

void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, RELAY_OFF);
  lampOn = false;
  pinMode(PIN_BOOT, INPUT_PULLUP);

  delay(1200);
  Serial.begin(115200);
  delay(400);
  for (int i = 0; i < 3; i++) { Serial.println("========== ALIVE LenMen 888 =========="); Serial.flush(); delay(100); }

  loadHeatRange();
  Serial.printf("RELAY_ACTIVE_LOW=%d AUTO <%.1f ON >=%.1f OFF\n", RELAY_ACTIVE_LOW, heatMin, heatMax);

  analogReadResolution(10);
  dht.begin();

#if USE_OLED
  delay(200);
  logLine(oledInit() ? "OLED OK" : "OLED FAIL");
#endif

  loadWifi();
  Serial.printf("Saved WiFi=%d\n", wifiCount);

  uint32_t t0 = millis();
  while (digitalRead(PIN_BOOT) == LOW && (millis() - t0) < 3000) delay(20);
  if (digitalRead(PIN_BOOT) == LOW) {
    logLine("BOOT hold -> clear WiFi");
    wifiCount = 0;
    saveWifi();
  }

#if USE_PORTAL
  if (wifiCount > 0 && connectSavedWifi()) {
#if USE_MQTT
    initMqtt();
#endif
  } else {
    startPortal();
  }
#else
  connectSavedWifi();
#if USE_MQTT
  if (WiFi.status() == WL_CONNECTED) initMqtt();
#endif
#endif

  oledShowStatus();
  logLine("setup() DONE");
}

void loop() {
  uint32_t now = millis();

#if USE_PORTAL
  if (portal) {
    if (server) server->handleClient();
    portalTryLoop();
    if (now - tOled >= 1500) { tOled = now; oledShowStatus(); }
    return;
  }
#endif

  if (WiFi.status() != WL_CONNECTED) {
    if (now - tWifi > 12000) {
      tWifi = now;
      if (connectSavedWifi()) {
        wifiFail = 0;
#if USE_MQTT
        initMqtt();
#endif
      } else if (++wifiFail >= 3) {
        wifiFail = 0;
#if USE_PORTAL
        startPortal();
#endif
      }
    }
    if (now - tOled >= 2000) { tOled = now; oledShowStatus(); }
    return;
  }

#if USE_MQTT
  if (!mqttInited) initMqtt();
  if (ws) ws->loop();
  if (mqtt) mqtt->update();
  if (mqtt && !mqtt->isConnected() && now - tMqtt > 5000) { tMqtt = now; mqttConnect(); }
#endif

  if (now - tCtrl >= 1000) {
    tCtrl = now;
    float h = dht.readHumidity(), t = dht.readTemperature();
    if (!isnan(h) && !isnan(t)) { tC = t; hP = h; }
    pH = readPh();
    autoCtrl();
  }

#if USE_OLED
  if (now - tOled >= 1500) { tOled = now; delay(5); oledShowStatus(); }
#endif

#if USE_MQTT
  if (now - tHb >= 30000) { tHb = now; mqttPub(CHIP_ID, "online"); }
  if (now - tTele >= 5000) {
    tTele = now;
    if (!isnan(tC) && !isnan(hP)) {
      Serial.printf("T=%.1f H=%.1f pH=%.2f range=%.0f-%.0f lamp=%s\n",
                    tC, hP, pH, heatMin, heatMax, lampOn ? "ON" : "OFF");
      mqttPub(DEV_TEMP, "{\"value\":" + String(tC, 1) + "}");
      mqttPub(DEV_HUMI, "{\"value\":" + String(hP, 1) + "}");
    }
    if (!isnan(pH)) mqttPub(DEV_PH, "{\"value\":" + String(pH, 2) + "}");
    mqttPub(DEV_LED, String("{\"value\":\"") + (lampOn ? "ON" : "OFF") + "\"}");
    mqttPub(DEV_MODE, String("{\"value\":\"") + (autoMode ? "ON" : "OFF") + "\"}");
    publishHeatRange();
  }
#endif
}
