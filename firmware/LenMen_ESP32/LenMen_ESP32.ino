/*
 * LenMen ESP32 #888 — đèn sưởi lên men
 * OLED: chỉ hiện T / H / pH / đèn / ngưỡng (không hiện WiFi)
 * WiFi + Portal: chỉ phục vụ App IoT (web cấu hình vẫn có)
 *
 * Pin: OLED SDA21 SCL22 | DHT4 | Relay27 | pH34
 * AUTO: chỉ khi đã nhận ngưỡng từ app. T < heatMin → BẬT | T >= heatMin → TẮT
 */

#define USE_OLED 1
#define USE_MQTT 1
#define USE_PORTAL 1
#define OLED_IS_SH1106 1
#define RELAY_ACTIVE_LOW 0

#include <Arduino.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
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

static float heatMin = 0, heatMax = 0;
static bool heatConfigured = false;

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
#define EE_HEAT_MAGIC 400
#define EE_HEAT_MIN 404
#define EE_HEAT_MAX 408
#define HEAT_MAGIC 0xA5A5A5A6UL
#define OLED_W 128
#define OLED_H 64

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
bool oledOk = false;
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
static void readSensors();
static void autoCtrl();

static void clampHeat() {
  if (heatMin < 5) heatMin = 5;
  if (heatMax > 45) heatMax = 45;
  if (heatMin > heatMax - 0.5f) heatMin = heatMax - 0.5f;
}

static void saveHeat() {
  clampHeat();
  EEPROM.begin(EEPROM_SIZE);
  uint32_t m = HEAT_MAGIC;
  EEPROM.put(EE_HEAT_MAGIC, m);
  EEPROM.put(EE_HEAT_MIN, heatMin);
  EEPROM.put(EE_HEAT_MAX, heatMax);
  EEPROM.commit();
  EEPROM.end();
}

static void loadHeat() {
  EEPROM.begin(EEPROM_SIZE);
  uint32_t m = 0;
  EEPROM.get(EE_HEAT_MAGIC, m);
  if (m == HEAT_MAGIC) {
    EEPROM.get(EE_HEAT_MIN, heatMin);
    EEPROM.get(EE_HEAT_MAX, heatMax);
    heatConfigured = true;
    clampHeat();
  }
  EEPROM.end();
}

static void setHeatRange(float mn, float mx, bool save) {
  heatMin = mn; heatMax = mx;
  heatConfigured = true;
  clampHeat();
  if (save) saveHeat();
  publishHeatRange();
}

#if USE_OLED
/** OLED chỉ thông số lên men — không hiện trạng thái WiFi */
static void oledShowStatus() {
  if (!oledOk || !oled) return;
  char buf[28], tStr[8], hStr[8];

  oled->clearDisplay();
  oled->setTextWrap(false);
  oled->cp437(true);

  // Header
  oled->fillRect(0, 0, OLED_W, 12, 1);
  oled->setTextColor(0);
  oled->setTextSize(1);
  oled->setCursor(2, 2);
  oled->print(F("LenMen #888"));
  oled->setCursor(88, 2);
  oled->print(autoMode ? F("AUTO") : F("MAN"));
  // Badge nhỏ khi đang portal (cấu hình) — không chiếm nội dung cảm biến
  if (portal) {
    oled->setCursor(70, 2);
    oled->print(F("CFG"));
  }
  oled->setTextColor(1);

  if (isnan(tC)) strcpy(tStr, "--.-"); else snprintf(tStr, sizeof(tStr), "%.1f", tC);
  if (isnan(hP)) strcpy(hStr, "--"); else snprintf(hStr, sizeof(hStr), "%.0f", hP);

  oled->setCursor(4, 16); oled->print(F("TEMP C"));
  oled->setTextSize(2); oled->setCursor(4, 26); oled->print(tStr);
  oled->setTextSize(1);
  oled->drawFastVLine(64, 16, 24, 1);
  oled->setCursor(70, 16); oled->print(F("HUMI %"));
  oled->setTextSize(2); oled->setCursor(70, 26); oled->print(hStr);
  oled->setTextSize(1);

  if (!heatConfigured) {
    oled->setCursor(2, 46); oled->print(F("CHUA DAT NGUONG"));
  } else {
    snprintf(buf, sizeof(buf), "<%.0f BAT  %.0f-%.0f TAT", heatMin, heatMin, heatMax);
    oled->setCursor(2, 46); oled->print(buf);
  }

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
  oled->display();
}

static bool oledInit() {
  Wire.begin(PIN_SDA, PIN_SCL);
  delay(30);
  Wire.setClock(100000);
  Wire.setTimeOut(80);
  delay(100);
#if OLED_IS_SH1106
  if (!oled) oled = new Adafruit_SH1106G(OLED_W, OLED_H, &Wire, -1);
  if (!oled->begin(0x3C, true)) { oledOk = false; return false; }
#else
  if (!oled) oled = new Adafruit_SSD1306(OLED_W, OLED_H, &Wire, -1);
  if (!oled->begin(SSD1306_SWITCHCAPVCC, 0x3C)) { oledOk = false; return false; }
#endif
  oledOk = true;
  oled->invertDisplay(false);
  oledShowStatus();
  return true;
}
#else
static void oledShowStatus() {}
#endif

static void saveWifi() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.put(0, wifiCount);
  int a = sizeof(wifiCount);
  for (int i = 0; i < MAX_WIFI; i++) { EEPROM.put(a, wifiList[i]); a += sizeof(WifiEntry); }
  EEPROM.commit();
  EEPROM.end();
}

static void loadWifi() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(0, wifiCount);
  if (wifiCount < 0 || wifiCount > MAX_WIFI) wifiCount = 0;
  int a = sizeof(wifiCount);
  for (int i = 0; i < MAX_WIFI; i++) { EEPROM.get(a, wifiList[i]); a += sizeof(WifiEntry); }
  EEPROM.end();
}

static void addWifi(const char *ssid, const char *pass) {
  for (int i = 0; i < wifiCount; i++) {
    if (strcmp(wifiList[i].ssid, ssid) == 0) {
      strncpy(wifiList[i].pass, pass, 31); wifiList[i].pass[31] = 0;
      saveWifi(); return;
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
  for (int i = 0; i < 8; i++) { sum += analogRead(PIN_PH); delay(1); }
  float p = 3.5f * ((sum / 8.0f) * (3.3f / 1023.0f));
  if (p < 0) p = 0; if (p > 14) p = 14;
  return p;
}

static void readSensors() {
  float h = dht.readHumidity(), t = dht.readTemperature();
  if (!isnan(h) && !isnan(t)) { tC = t; hP = h; }
  pH = readPh();
}

static void setLamp(bool on, bool doPub) {
  lampOn = on;
  digitalWrite(PIN_RELAY, on ? RELAY_ON : RELAY_OFF);
#if USE_MQTT
  if (doPub && mqtt && mqtt->isConnected()) {
    mqtt->publish(String("tele/") + DEV_LED + "/status",
                  String("{\"value\":\"") + (on ? "ON" : "OFF") + "\"}", false, 0);
  }
#else
  (void)doPub;
#endif
}

static void autoCtrl() {
  if (!autoMode || isnan(tC)) return;
  if (!heatConfigured) {
    if (lampOn) setLamp(false, true);
    return;
  }
  // Dưới ngưỡng dưới → bật sưởi; trong ngưỡng (hoặc cao hơn) → tắt để tiết kiệm
  if (tC < heatMin) {
    if (!lampOn) setLamp(true, true);
  } else {
    if (lampOn) setLamp(false, true);
  }
}

/** Kết nối nhanh: KHÔNG scan — thử WiFi đã lưu (mới nhất trước), tối đa ~8s/mạng */
static bool connectSavedWifi() {
  if (wifiCount <= 0) return false;
  WiFi.persistent(false);
  WiFi.setSleep(false);
  WiFi.mode(WIFI_STA);
  delay(50);

  for (int w = wifiCount - 1; w >= 0; w--) {
    Serial.printf("WiFi try %s\n", wifiList[w].ssid);
    WiFi.begin(wifiList[w].ssid, wifiList[w].pass);
    for (int i = 0; i < 16; i++) {  // 16 x 500ms = 8s
      if (WiFi.status() == WL_CONNECTED) {
        Serial.print("WiFi OK "); Serial.println(WiFi.localIP());
        return true;
      }
      delay(500);
    }
    WiFi.disconnect(true);
    delay(50);
  }
  logLine("WiFi FAIL");
  return false;
}

static void ensureSoftAP() {
  WiFi.setSleep(false);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID, NULL, 6, false, 4);
}

#if USE_MQTT
static void mqttPub(const char *dev, const String &payload) {
  if (!mqtt || !mqtt->isConnected()) return;
  mqtt->publish(String("tele/") + dev + "/status", payload, false, 0);
}

static void publishHeatRange() {
  if (!heatConfigured) return;
  mqttPub(DEV_HMIN, "{\"value\":" + String(heatMin, 1) + "}");
  mqttPub(DEV_HMAX, "{\"value\":" + String(heatMax, 1) + "}");
}

static void onCmd(const String &topic, const String &raw) {
  String cmd = raw; cmd.trim();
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
    if (v > 0) {
      if (heatConfigured || heatMax >= 5) setHeatRange(v, heatMax, true);
      else heatMin = v;
    }
  } else if (topic.indexOf(DEV_HMAX) >= 0) {
    float v = cmd.toFloat();
    if (v > 0) {
      if (heatConfigured || heatMin >= 5) setHeatRange(heatMin, v, true);
      else heatMax = v;
    }
  }
}

static void mqttConnect() {
  if (!mqtt || !ws || mqtt->isConnected() || !ws->isConnected()) return;
  String id = String("LM") + String((uint32_t)ESP.getEfuseMac(), HEX);
  mqtt->setWill(String("tele/") + CHIP_ID + "/status", "offline", true, 1);
  if (!mqtt->connect(id, "", "")) return;
  mqttPub(CHIP_ID, "online");
  publishHeatRange();
  mqtt->subscribe(String("cmnd/") + DEV_LED + "/POWER", [](const char *p, unsigned n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i]; onCmd(String("cmnd/") + DEV_LED, s);
  });
  delay(20);
  mqtt->subscribe(String("cmnd/") + DEV_MODE + "/POWER", [](const char *p, unsigned n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i]; onCmd(String("cmnd/") + DEV_MODE, s);
  });
  delay(20);
  mqtt->subscribe(String("cmnd/") + DEV_HMIN + "/VALUE", [](const char *p, unsigned n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i]; onCmd(String("cmnd/") + DEV_HMIN, s);
  });
  delay(20);
  mqtt->subscribe(String("cmnd/") + DEV_HMAX + "/VALUE", [](const char *p, unsigned n) {
    String s; for (unsigned i = 0; i < n; i++) s += p[i]; onCmd(String("cmnd/") + DEV_HMAX, s);
  });
}

static void initMqtt() {
  if (mqttInited) return;
  mqttInited = true;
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
<title>LenMen WiFi</title><style>
body{font-family:system-ui;background:#0a1a14;color:#e4f5ec;padding:16px;max-width:420px;margin:auto}
input,button{width:100%;padding:12px;margin:8px 0;border:0;border-radius:10px;box-sizing:border-box}
button{background:#2db88a;color:#0a1a14;font-weight:700}
#list div{padding:10px;background:#122820;margin:4px 0;border-radius:8px}
</style></head><body>
<h2>LenMen WiFi #888</h2>
<p>Cau hinh mang cho App IoT. Man OLED chi hien cam bien.</p>
<button onclick="scan()">Quet WiFi</button>
<div id="list"></div>
<input id="ssid" placeholder="SSID">
<input id="pass" type="password" placeholder="Mat khau">
<button onclick="go()">Ket noi</button>
<pre id="st"></pre>
<script>
async function scan(){
  list.innerHTML='Dang quet...';
  try{
    const a=await (await fetch('/scan')).json();
    list.innerHTML=a.map(x=>`<div onclick="ssid.value=${JSON.stringify(x.ssid)}">${x.ssid} (${x.rssi})</div>`).join('')||'Khong thay mang';
  }catch(e){list.innerHTML='Loi quet'}
}
async function go(){
  const body='ssid='+encodeURIComponent(ssid.value)+'&pass='+encodeURIComponent(pass.value);
  st.textContent=JSON.stringify(await (await fetch('/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body})).json());
}
</script></body></html>
)HTML";

static void handleRoot() { server->send_P(200, "text/html", PAGE); }

static void handleScan() {
  // Scan 1 lần — nhanh, không đụng OLED
  WiFi.mode(WIFI_AP_STA);
  delay(100);
  ensureSoftAP();
  int n = WiFi.scanNetworks(false, false);
  String j = "[";
  for (int i = 0; i < n && i < 24; i++) {
    if (i) j += ',';
    String s = WiFi.SSID(i); s.replace("\"", "");
    j += "{\"ssid\":\"" + s + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
  }
  if (n > 0) WiFi.scanDelete();
  j += "]";
  ensureSoftAP();
  server->send(200, "application/json", j);
}

static void handleConnect() {
  String ssid = server->arg("ssid"), pass = server->arg("pass");
  ssid.trim();
  if (!ssid.length() || tryWifi) {
    server->send(200, "application/json", "{\"ok\":false}");
    return;
  }
  strncpy(trySsid, ssid.c_str(), 32); trySsid[32] = 0;
  strncpy(tryPass, pass.c_str(), 64); tryPass[64] = 0;
  tryWifi = true; tryBegan = false; tryStart = millis();
  server->send(200, "application/json", "{\"ok\":true,\"msg\":\"trying\"}");
}

static void portalTryLoop() {
  if (!tryWifi) return;
  if (!tryBegan) {
    tryBegan = true;
    WiFi.mode(WIFI_AP_STA);
    delay(80);
    ensureSoftAP();
    WiFi.begin(trySsid, tryPass);
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    addWifi(trySsid, tryPass);
    tryWifi = false;
    delay(800);
    ESP.restart();
    return;
  }
  if (millis() - tryStart > 15000UL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    delay(80);
    ensureSoftAP();
    tryWifi = false; tryBegan = false;
  }
}

static void startPortal() {
  portal = true;
  tryWifi = false;
  WiFi.persistent(false);
  WiFi.setSleep(false);
  WiFi.mode(WIFI_AP);
  delay(150);
  ensureSoftAP();

  if (!server) server = new WebServer(80);
  server->on("/", handleRoot);
  server->on("/scan", HTTP_GET, handleScan);
  server->on("/connect", HTTP_POST, handleConnect);
  server->onNotFound([]() {
    server->sendHeader("Location", "http://192.168.4.1/", true);
    server->send(302, "text/plain", "");
  });
  server->begin();
  logLine("Portal: LenMen_ESP32 -> http://192.168.4.1");
}
#endif

void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, RELAY_OFF);
  lampOn = false;
  pinMode(PIN_BOOT, INPUT_PULLUP);

  delay(800);
  Serial.begin(115200);
  delay(200);
  Serial.println(F("ALIVE LenMen 888"));

  loadHeat();
  analogReadResolution(10);
  dht.begin();

#if USE_OLED
  logLine(oledInit() ? "OLED OK" : "OLED FAIL");
#endif

  loadWifi();
  if (heatConfigured) Serial.printf("WiFi saved=%d heat=%.0f..%.0f\n", wifiCount, heatMin, heatMax);
  else Serial.printf("WiFi saved=%d heat=unset\n", wifiCount);

  // Giữ BOOT 2s để xóa WiFi
  uint32_t t0 = millis();
  while (digitalRead(PIN_BOOT) == LOW && millis() - t0 < 2000) delay(10);
  if (digitalRead(PIN_BOOT) == LOW) {
    wifiCount = 0; saveWifi();
    logLine("Cleared WiFi");
  }

  // Đọc cảm biến ngay — OLED có số trước khi WiFi xong
  readSensors();
  oledShowStatus();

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
  logLine("setup DONE");
}

void loop() {
  uint32_t now = millis();

  // Cảm biến + OLED luôn chạy (kể cả khi portal / mất WiFi)
  if (now - tCtrl >= 1000) {
    tCtrl = now;
    readSensors();
    autoCtrl();
  }
#if USE_OLED
  if (now - tOled >= 1500) {
    tOled = now;
    oledShowStatus();
  }
#endif

#if USE_PORTAL
  if (portal) {
    if (server) server->handleClient();
    portalTryLoop();
    return;
  }
#endif

  if (WiFi.status() != WL_CONNECTED) {
    if (now - tWifi > 15000) {
      tWifi = now;
      if (connectSavedWifi()) {
        wifiFail = 0;
#if USE_MQTT
        initMqtt();
#endif
      } else if (++wifiFail >= 2) {
        wifiFail = 0;
#if USE_PORTAL
        startPortal();
#endif
      }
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
  if (now - tHb >= 30000) { tHb = now; mqttPub(CHIP_ID, "online"); }
  if (now - tTele >= 5000) {
    tTele = now;
    if (!isnan(tC) && !isnan(hP)) {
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
