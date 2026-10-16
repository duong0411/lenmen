/*
 * LenMen ESP32 — Chip 888
 * OLED 1.3" I2C: SDA=21, SCL=22 — dùng SH1106 (không phải SSD1306)
 * Pin: DHT11 4 | Relay 27 | pH 34
 *
 * AUTO đèn: T < 26°C → BẬT | T >= 32°C → TẮT | 26–32 giữ trạng thái
 *
 * Thư viện cần: Adafruit SH110X, Adafruit GFX, DHT sensor library,
 * WebSockets, MQTTPubSubClient
 */

#define USE_OLED   1
#define USE_MQTT   1
#define USE_PORTAL 1

// 1 = OLED 1.3" SH1106 (khuyến nghị). 0 = thử SSD1306 nếu module ghi SSD1306.
#define OLED_IS_SH1106 1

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

static const int PIN_SDA   = 21;
static const int PIN_SCL   = 22;
static const int PIN_DHT   = 4;
static const int PIN_RELAY = 27;
static const int PIN_PH    = 34;
static const int PIN_BOOT  = 0;

static const int RELAY_ON  = LOW;
static const int RELAY_OFF = HIGH;

// AUTO theo nhiệt độ môi trường
static const float TEMP_ON  = 26.0f;  // T < 26 → bật đèn
static const float TEMP_OFF = 32.0f;  // T >= 32 → tắt đèn

static const char *AP_SSID = "LenMen_ESP32";
static const char *CHIP_ID = "888";
static const char *MQTT_HOST = "mqtt.duynguyen.io.vn";
static const int   MQTT_PORT = 443;
static const char *MQTT_PATH = "/mqtt";

static const char *DEV_TEMP = "888_temp_livingroom";
static const char *DEV_HUMI = "888_humi_living_room";
static const char *DEV_LED  = "888_led1";
static const char *DEV_MODE = "888_fan_livingroom";
static const char *DEV_PH   = "888_ph_ferment";

#define EEPROM_SIZE 512
#define MAX_WIFI 5
#define OLED_W 128
#define OLED_H 64
#define OLED_I2C_HZ 100000UL
#define OLED_ADDR 0x3C

struct WifiEntry {
  char ssid[32];
  char pass[32];
};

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
bool oledOk = false;
bool oledBusy = false;
#endif
#if USE_MQTT
WebSocketsClient *ws = nullptr;
MQTTPubSubClient *mqtt = nullptr;
bool mqttInited = false;
#endif

bool portal = false;
bool autoMode = true;
bool lampOn = false;
float tC = NAN, hP = NAN, pH = NAN;

bool tryWifi = false;
bool tryBegan = false;
char trySsid[33];
char tryPass[65];
uint32_t tryStart = 0;

uint32_t tTele = 0, tCtrl = 0, tOled = 0, tHb = 0, tMqtt = 0, tWifi = 0;
int wifiFail = 0;

IPAddress apIP(192, 168, 4, 1);

static void logLine(const char *s) {
  Serial.println(s);
  Serial.flush();
}

static void setLamp(bool on, bool doPub);

#if USE_OLED
static void oledPad(char *dst, size_t n, const char *src) {
  if (n == 0) return;
  size_t i = 0;
  if (src) {
    while (src[i] && i + 1 < n) {
      dst[i] = src[i];
      i++;
    }
  }
  while (i + 1 < n) dst[i++] = ' ';
  dst[n - 1] = 0;
}

static void oledDrawRaw(const char *l0, const char *l1, const char *l2,
                        const char *l3, const char *l4, const char *l5,
                        const char *l6, const char *l7) {
  if (!oledOk || !oled || oledBusy) return;

  char row[22];
  oled->clearDisplay();
  oled->setTextSize(1);
  oled->setTextColor(1);  // pixel sáng (SH1106 / SSD1306)
  oled->setTextWrap(false);
  oled->cp437(true);

  const char *lines[8] = {l0, l1, l2, l3, l4, l5, l6, l7};
  for (int i = 0; i < 8; i++) {
    oledPad(row, sizeof(row), lines[i] ? lines[i] : "");
    oled->setCursor(0, i * 8);
    oled->print(row);
  }
  oled->display();
}

static void oledShowStatus() {
  if (!oledOk || !oled || oledBusy) return;

  char l0[22], l1[22], l2[22], l3[22];
  char l4[22], l5[22], l6[22], l7[22];

  snprintf(l0, sizeof(l0), "LenMen #%s", CHIP_ID);

  if (portal) {
    snprintf(l1, sizeof(l1), "MODE: PORTAL");
    snprintf(l2, sizeof(l2), "AP: %s", AP_SSID);
    snprintf(l3, sizeof(l3), "IP: 192.168.4.1");
    snprintf(l4, sizeof(l4), "Clients: %d", WiFi.softAPgetStationNum());
    if (tryWifi) {
      snprintf(l5, sizeof(l5), "Thu: %.12s", trySsid);
      uint32_t left = (millis() - tryStart < 20000UL)
                          ? (20000UL - (millis() - tryStart)) / 1000UL
                          : 0;
      snprintf(l6, sizeof(l6), "Con lai: %lus", (unsigned long)left);
    } else {
      snprintf(l5, sizeof(l5), "Mo http://192.168.4.1");
      snprintf(l6, sizeof(l6), "Quet WiFi & ket noi");
    }
    snprintf(l7, sizeof(l7), "Den:%s | %s", lampOn ? "ON " : "OFF",
             autoMode ? "AUTO" : "MAN ");
  } else {
    bool wifiOk = (WiFi.status() == WL_CONNECTED);
#if USE_MQTT
    bool mqttOk = (mqtt && mqtt->isConnected());
#else
    bool mqttOk = false;
#endif
    snprintf(l1, sizeof(l1), "MODE: %s", autoMode ? "AUTO" : "MANUAL");
    if (wifiOk) {
      snprintf(l2, sizeof(l2), "WiFi: OK");
      snprintf(l3, sizeof(l3), "%s", WiFi.localIP().toString().c_str());
    } else {
      snprintf(l2, sizeof(l2), "WiFi: MAT");
      snprintf(l3, sizeof(l3), "Dang ket noi...");
    }
    if (isnan(tC) || isnan(hP)) {
      snprintf(l4, sizeof(l4), "T:--.-  H:--");
    } else {
      snprintf(l4, sizeof(l4), "T:%.1fC H:%.0f%%", tC, hP);
    }
    if (isnan(pH)) {
      snprintf(l5, sizeof(l5), "pH: --.--");
    } else {
      snprintf(l5, sizeof(l5), "pH: %.2f", pH);
    }
    snprintf(l6, sizeof(l6), "Den: %s", lampOn ? "BAT" : "TAT");
    snprintf(l7, sizeof(l7), "MQTT: %s", mqttOk ? "OK" : "OFF");
  }

  oledDrawRaw(l0, l1, l2, l3, l4, l5, l6, l7);
}

static void oledShow(const char *a, const char *b = "", const char *c = "",
                     const char *d = "") {
  oledDrawRaw(a, b, c, d, "", "", "", "");
}

static bool oledInit() {
  // I2C: SDA=21, SCL=22 — ổn định cho OLED 1.3"
  Wire.begin(PIN_SDA, PIN_SCL);
  delay(50);
  Wire.setClock(OLED_I2C_HZ);
  Wire.setTimeOut(100);
  delay(200);

  // Quét địa chỉ I2C để xác nhận OLED có trên bus
  bool found3c = false, found3d = false;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("I2C device 0x%02X\n", addr);
      if (addr == 0x3C) found3c = true;
      if (addr == 0x3D) found3d = true;
    }
  }
  uint8_t addr = found3c ? 0x3C : (found3d ? 0x3D : OLED_ADDR);
  Serial.printf("OLED addr try 0x%02X SH1106=%d\n", addr, OLED_IS_SH1106);

#if OLED_IS_SH1106
  if (!oled) oled = new Adafruit_SH1106G(OLED_W, OLED_H, &Wire, -1);
  // begin(addr, reset) — reset=-1 đã gắn trong ctor
  if (!oled->begin(addr, true)) {
    oledOk = false;
    return false;
  }
#else
  if (!oled) oled = new Adafruit_SSD1306(OLED_W, OLED_H, &Wire, -1);
  if (!oled->begin(SSD1306_SWITCHCAPVCC, addr)) {
    oledOk = false;
    return false;
  }
#endif

  oledOk = true;
  oled->setRotation(0);
  oled->clearDisplay();
  oled->setTextSize(1);
  oled->setTextColor(1);
  oled->setCursor(0, 0);
  oled->println(F("LenMen OLED OK"));
  oled->display();
  delay(80);
  oled->invertDisplay(false);
  return true;
}
#else
static void oledShowStatus() {}
static void oledShow(const char *, const char * = "", const char * = "",
                     const char * = "") {}
#endif

static void saveWifi() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.put(0, wifiCount);
  int addr = sizeof(wifiCount);
  for (int i = 0; i < MAX_WIFI; i++) {
    EEPROM.put(addr, wifiList[i]);
    addr += sizeof(WifiEntry);
  }
  EEPROM.commit();
  EEPROM.end();
}

static void loadWifi() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(0, wifiCount);
  if (wifiCount < 0 || wifiCount > MAX_WIFI) wifiCount = 0;
  int addr = sizeof(wifiCount);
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
  for (int i = 0; i < 10; i++) {
    sum += analogRead(PIN_PH);
    delay(1);
  }
  float v = (sum / 10.0f) * (3.3f / 1023.0f);
  float p = 3.5f * v;
  if (p < 0) p = 0;
  if (p > 14) p = 14;
  return p;
}

static void setLamp(bool on, bool doPub) {
  lampOn = on;
  digitalWrite(PIN_RELAY, on ? RELAY_ON : RELAY_OFF);
#if USE_MQTT
  if (doPub && mqtt && mqtt->isConnected()) {
    String body = String("{\"value\":\"") + (on ? "ON" : "OFF") + "\"}";
    mqtt->publish(String("tele/") + DEV_LED + "/status", body, false, 0);
  }
#else
  (void)doPub;
#endif
}

static bool connectSavedWifi() {
  if (wifiCount <= 0) return false;
  logLine("WiFi: STA connect...");
  WiFi.mode(WIFI_STA);
  delay(200);
  WiFi.disconnect();
  delay(200);

#if USE_OLED
  oledBusy = true;
#endif
  int n = WiFi.scanNetworks(false, false);
  int best = wifiCount - 1;
  int bestRssi = -999;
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

static void onCmd(const String &topic, const String &raw) {
  String cmd = raw;
  cmd.trim();
  cmd.toUpperCase();
  Serial.printf("CMD %s=%s\n", topic.c_str(), cmd.c_str());
  if (topic.indexOf(DEV_LED) >= 0) {
    if (autoMode) {
      mqttPub(DEV_LED, String("{\"value\":\"") + (lampOn ? "ON" : "OFF") + "\"}");
      return;
    }
    setLamp(cmd == "ON", true);
  } else if (topic.indexOf(DEV_MODE) >= 0) {
    autoMode = !(cmd == "OFF" || cmd == "0" || cmd == "MANUAL");
    mqttPub(DEV_MODE, String("{\"value\":\"") + (autoMode ? "ON" : "OFF") + "\"}");
  }
}

static void mqttConnect() {
  if (!mqtt || !ws) return;
  if (mqtt->isConnected()) return;
  if (!ws->isConnected()) return;

  String id = String("LM") + String((uint32_t)ESP.getEfuseMac(), HEX);
  mqtt->setWill(String("tele/") + CHIP_ID + "/status", "offline", true, 1);
  if (!mqtt->connect(id, "", "")) {
    logLine("MQTT fail");
    return;
  }
  logLine("MQTT OK");
  mqttPub(CHIP_ID, "online");
  mqtt->subscribe(String("cmnd/") + DEV_LED + "/POWER", [](const char *p, unsigned int n) {
    String s;
    for (unsigned i = 0; i < n; i++) s += p[i];
    onCmd(String("cmnd/") + DEV_LED, s);
  });
  delay(40);
  mqtt->subscribe(String("cmnd/") + DEV_MODE + "/POWER", [](const char *p, unsigned int n) {
    String s;
    for (unsigned i = 0; i < n; i++) s += p[i];
    onCmd(String("cmnd/") + DEV_MODE, s);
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
#endif

#if USE_PORTAL
static const char PAGE[] PROGMEM = R"HTML(
<!doctype html><html><head><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1">
<title>LenMen</title><style>
body{font-family:sans-serif;background:#111;color:#eee;padding:16px}
input,button{width:100%;padding:12px;margin:8px 0;box-sizing:border-box}
button{background:#2db88a;color:#111;border:0;font-weight:700}
</style></head><body>
<h2>LenMen WiFi #888</h2>
<button onclick="scan()">1. Quet mang</button>
<div id="list"></div>
<input id="ssid" placeholder="Ten WiFi">
<input id="pass" type="password" placeholder="Mat khau">
<button onclick="go()">2. Ket noi</button>
<pre id="st"></pre>
<script>
async function scan(){
  list.innerHTML='Dang quet...';
  try{
    const a=await (await fetch('/scan')).json();
    list.innerHTML=a.map(x=>`<div style="padding:8px;background:#222;margin:4px 0"
      onclick="ssid.value='${x.ssid}'">${x.ssid} (${x.rssi})</div>`).join('')||'Khong thay mang';
  }catch(e){list.innerHTML='Loi quet'}
}
async function go(){
  st.textContent='Dang thu ket noi... xem Serial/OLED';
  const body='ssid='+encodeURIComponent(ssid.value)+'&pass='+encodeURIComponent(pass.value);
  const r=await (await fetch('/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body})).json();
  st.textContent=JSON.stringify(r,null,2);
}
</script></body></html>
)HTML";

static void handleRoot() { server->send_P(200, "text/html", PAGE); }

static void handleScan() {
  WiFi.mode(WIFI_AP_STA);
  delay(200);
#if USE_OLED
  oledBusy = true;
  oledShow("Dang quet WiFi", "Vui long doi...", "", "");
#endif
  int n = WiFi.scanNetworks(false, false);
  String j = "[";
  for (int i = 0; i < n; i++) {
    if (i) j += ',';
    String s = WiFi.SSID(i);
    s.replace("\"", "");
    j += "{\"ssid\":\"" + s + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
  }
  if (n > 0) WiFi.scanDelete();
  j += "]";
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID);
#if USE_OLED
  oledBusy = false;
  oledShowStatus();
#endif
  server->send(200, "application/json", j);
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
  trySsid[32] = 0;
  tryPass[64] = 0;
  tryWifi = true;
  tryBegan = false;
  tryStart = millis();
  server->send(200, "application/json", "{\"ok\":true,\"msg\":\"trying 20s\"}");
}

static void portalTryLoop() {
  if (!tryWifi) return;
  if (!tryBegan) {
    tryBegan = true;
    oledShowStatus();
    logLine("Portal try WiFi...");
    WiFi.mode(WIFI_AP_STA);
    delay(150);
    WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
    WiFi.softAP(AP_SSID);
    delay(100);
    WiFi.begin(trySsid, tryPass);
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    addWifi(trySsid, tryPass);
    oledShow("WiFi OK", WiFi.localIP().toString().c_str(), "Restart...", "");
    logLine("Portal WiFi OK -> restart");
    tryWifi = false;
    delay(1500);
    ESP.restart();
    return;
  }
  if (millis() - tryStart > 20000UL) {
    logLine("Portal WiFi timeout");
    WiFi.disconnect();
    delay(100);
    WiFi.mode(WIFI_AP);
    delay(100);
    WiFi.softAP(AP_SSID);
    tryWifi = false;
    tryBegan = false;
    oledShowStatus();
  }
}

static void startPortal() {
  portal = true;
  tryWifi = false;
  logLine("Start SoftAP portal");
  WiFi.persistent(false);
  WiFi.disconnect();
  delay(300);
  WiFi.mode(WIFI_OFF);
  delay(300);
  WiFi.mode(WIFI_AP);
  delay(300);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  bool ok = WiFi.softAP(AP_SSID);
  Serial.printf("softAP=%d ip=%s\n", ok, WiFi.softAPIP().toString().c_str());

  if (!server) server = new WebServer(80);
  server->on("/", handleRoot);
  server->on("/scan", handleScan);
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
  // T < 26 → BẬT | T >= 32 → TẮT | giữa 26–32 giữ nguyên
  if (tC < TEMP_ON) {
    if (!lampOn) setLamp(true, true);
  } else if (tC >= TEMP_OFF) {
    if (lampOn) setLamp(false, true);
  }
}

void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);

  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, RELAY_OFF);
  pinMode(PIN_BOOT, INPUT_PULLUP);

  delay(1500);
  Serial.begin(115200);
  delay(500);

  for (int i = 0; i < 5; i++) {
    Serial.println("========== ALIVE LenMen 888 ==========");
    Serial.flush();
    delay(150);
  }
  Serial.printf("Reset reason = %d\n", (int)esp_reset_reason());
  Serial.printf("OLED SH1106=%d SDA=%d SCL=%d\n", OLED_IS_SH1106, PIN_SDA, PIN_SCL);
  Serial.printf("AUTO: ON if T<%.0f  OFF if T>=%.0f\n", TEMP_ON, TEMP_OFF);

  analogReadResolution(10);
  dht.begin();
  logLine("DHT begin OK");

#if USE_OLED
  delay(300);
  logLine(oledInit() ? "OLED OK" : "OLED FAIL — check SDA21 SCL22 + SH1106 lib");
  oledShow("LenMen 888", "Boot OK", "Dang khoi dong", "");
#endif

  loadWifi();
  Serial.printf("Saved WiFi count = %d\n", wifiCount);

  uint32_t t0 = millis();
  while (digitalRead(PIN_BOOT) == LOW && (millis() - t0) < 3000) {
    delay(20);
  }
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
    if (now - tOled >= 1500) {
      tOled = now;
      oledShowStatus();
    }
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
    if (now - tOled >= 2000) {
      tOled = now;
      oledShowStatus();
    }
    return;
  }

#if USE_MQTT
  if (!mqttInited) initMqtt();
  if (ws) ws->loop();
  if (mqtt) mqtt->update();
  if (mqtt && !mqtt->isConnected() && now - tMqtt > 5000) {
    tMqtt = now;
    mqttConnect();
  }
#endif

  if (now - tCtrl >= 1000) {
    tCtrl = now;
    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (!isnan(h) && !isnan(t)) {
      tC = t;
      hP = h;
    }
    pH = readPh();
    autoCtrl();
  }

#if USE_OLED
  if (now - tOled >= 2000) {
    tOled = now;
    delay(5);
    oledShowStatus();
  }
#endif

#if USE_MQTT
  if (now - tHb >= 30000) {
    tHb = now;
    mqttPub(CHIP_ID, "online");
  }
  if (now - tTele >= 5000) {
    tTele = now;
    if (!isnan(tC) && !isnan(hP)) {
      Serial.printf("T=%.1f H=%.1f pH=%.2f mode=%s lamp=%s\n",
                    tC, hP, pH, autoMode ? "AUTO" : "MAN", lampOn ? "ON" : "OFF");
      mqttPub(DEV_TEMP, "{\"value\":" + String(tC, 1) + "}");
      mqttPub(DEV_HUMI, "{\"value\":" + String(hP, 1) + "}");
    }
    if (!isnan(pH)) mqttPub(DEV_PH, "{\"value\":" + String(pH, 2) + "}");
    mqttPub(DEV_LED, String("{\"value\":\"") + (lampOn ? "ON" : "OFF") + "\"}");
    mqttPub(DEV_MODE, String("{\"value\":\"") + (autoMode ? "ON" : "OFF") + "\"}");
  }
#endif
}
