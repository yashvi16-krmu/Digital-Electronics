/*
  Smart Medicine and Habit Dispenser  -  ESP32 firmware
  EDUCATIONAL PROTOTYPE - not a medical device. Test with dummy objects only.

  Libraries (Arduino Library Manager):
    RTClib (Adafruit), LiquidCrystal I2C (Frank de Brabander), ESP32Servo
  Board: "ESP32C3 Dev Module" (esp32 core by Espressif), USB CDC On Boot = Enabled
  Hardware: ESP32-C3 Super Mini
*/

#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <RTClib.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "dashboard.h"

// ===================== USER CONFIG =====================
const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";

const char* WEB_USER = "admin";          // dashboard login
const char* WEB_PASS = "change-me";      // CHANGE THIS

// Optional Telegram notifications (leave TG_TOKEN empty to disable)
const char* TG_TOKEN = "";               // from @BotFather
const char* TG_CHAT  = "";               // your chat id

const long  GMT_OFFSET_SEC = 19800;      // India (IST = UTC+5:30)

// Pins
#define PIN_SDA     6      // I2C data  (LCD + DS3231)
#define PIN_SCL     7      // I2C clock (LCD + DS3231)
#define PIN_SERVO   3      // servo signal
#define PIN_LED     4      // red LED (through resistor)
#define PIN_BUTTON  9      // onboard BOOT button of the C3 Super Mini (acknowledge)
#define PIN_LIMIT   10     // optional limit switch (other leg to GND)
#define LCD_ADDR    0x27   // try 0x3F if the LCD stays blank

// Behaviour
#define MAX_ALARMS          6
#define SLOT_ANGLE_STEP     30      // degrees between compartments
#define PARK_ANGLE          180     // sealed position (no compartment open)
#define ALERT_WINDOW_MS     180000UL // 3 min to acknowledge, then MISSED
#define OPEN_HOLD_MS        10000UL  // time compartment stays aligned
#define ENABLE_LIMIT_CHECK  false    // set true only if a limit switch is fitted
#define ALLOW_WEB_ACK_MEDICINE false // true = medicine can also be acknowledged from the dashboard
#define ENABLE_TEST_ENDPOINT true    // /api/test for servo calibration
// =======================================================

struct Alarm {
  bool    en;
  uint8_t h, m;
  uint8_t slot;     // compartment 0..5 (medicine only)
  uint8_t type;     // 0 = medicine (dispense), 1 = habit (reminder only)
  char    label[17];
};

struct LogEntry { uint32_t ts; char msg[48]; };

enum State { ST_IDLE, ST_ALERTING, ST_OPEN };

RTC_DS3231 rtc;
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);
Servo servo;
Preferences prefs;
WebServer server(80);

Alarm    alarms[MAX_ALARMS];
int      lastFired[MAX_ALARMS];
LogEntry logbuf[30];
int      logHead = 0, logCount = 0;

State         state = ST_IDLE;
int           activeIdx = -1;
unsigned long alertStart = 0, openUntil = 0, lastTick = 0;
bool          ntpSynced = false;
unsigned long lastWifiTry = 0;

// ---------- helpers ----------
String urlEnc(const String& s) {
  String o; char b[4];
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.') o += c;
    else { snprintf(b, sizeof(b), "%%%02X", (uint8_t)c); o += b; }
  }
  return o;
}

void notify(const String& msg) {
  if (!strlen(TG_TOKEN) || WiFi.status() != WL_CONNECTED) return;
  WiFiClientSecure c; c.setInsecure();   // prototype only; pin a cert for production
  HTTPClient h;
  String url = String("https://api.telegram.org/bot") + TG_TOKEN +
               "/sendMessage?chat_id=" + TG_CHAT + "&text=" + urlEnc(msg);
  if (h.begin(c, url)) { h.setTimeout(4000); h.GET(); h.end(); }
}

void logEvent(const char* msg) {
  LogEntry& e = logbuf[logHead];
  e.ts = rtc.now().unixtime();
  strncpy(e.msg, msg, sizeof(e.msg) - 1);
  e.msg[sizeof(e.msg) - 1] = 0;
  logHead = (logHead + 1) % 30;
  if (logCount < 30) logCount++;
  Serial.printf("[LOG] %s\n", msg);
}

void loadDefaults() {
  memset(alarms, 0, sizeof(alarms));
  alarms[0] = {true, 8, 0, 0, 0, "Morning tablet"};
  alarms[1] = {true, 11, 0, 0, 1, "Drink water"};
  alarms[2] = {false, 14, 0, 1, 0, "Afternoon dose"};
  alarms[3] = {true, 16, 0, 0, 1, "Stretch break"};
  alarms[4] = {false, 20, 0, 2, 0, "Evening tablet"};
  alarms[5] = {false, 22, 30, 0, 1, "Sleep time"};
}

void saveAlarms() {
  prefs.putBytes("alarms", alarms, sizeof(alarms));
}

void loadAlarms() {
  size_t n = prefs.getBytes("alarms", alarms, sizeof(alarms));
  if (n != sizeof(alarms)) { loadDefaults(); saveAlarms(); }
}

// ---------- hardware actions ----------
void led(bool on)  { digitalWrite(PIN_LED, on); }

void moveServo(int angle) {
  servo.attach(PIN_SERVO, 500, 2400);
  servo.write(constrain(angle, 0, 180));
  delay(1200);
}
void releaseServo() { servo.detach(); }

void showMsg(const char* l1, const char* l2 = "") {
  char b[17];
  lcd.clear();
  snprintf(b, sizeof(b), "%-16s", l1); lcd.setCursor(0, 0); lcd.print(b);
  snprintf(b, sizeof(b), "%-16s", l2); lcd.setCursor(0, 1); lcd.print(b);
}

void dispense(uint8_t slot) {
  if (slot >= MAX_ALARMS) slot = 0;
  moveServo(slot * SLOT_ANGLE_STEP);
  bool aligned = true;
  if (ENABLE_LIMIT_CHECK) aligned = (digitalRead(PIN_LIMIT) == LOW);
  if (aligned) {
    char b[48]; snprintf(b, sizeof(b), "DISPENSED slot %d", slot + 1);
    logEvent(b);
    notify(String("Dose released from slot ") + (slot + 1));
  } else {
    logEvent("ALIGN FAIL - check mechanism");
    notify("WARNING: dispenser alignment failed (possible jam)");
  }
  releaseServo();
  openUntil = millis() + OPEN_HOLD_MS;
  state = ST_OPEN;
}

void startAlert(int i) {
  activeIdx = i; state = ST_ALERTING; alertStart = millis();
  char b[48]; snprintf(b, sizeof(b), "REMIND: %s", alarms[i].label);
  logEvent(b);
  notify(String("Reminder: ") + alarms[i].label);
}

void acknowledge(bool fromWeb) {
  if (state != ST_ALERTING || activeIdx < 0) return;
  Alarm& a = alarms[activeIdx];
  if (fromWeb && a.type == 0 && !ALLOW_WEB_ACK_MEDICINE) return;   // SAFETY: medicine ack must be physical
  led(false); lcd.backlight();
  char b[48]; snprintf(b, sizeof(b), "ACK: %s", a.label);
  logEvent(b);
  if (a.type == 0) { showMsg("Dispensing", a.label); dispense(a.slot); }
  else state = ST_IDLE;
}

void closeCompartment() {
  moveServo(PARK_ANGLE);
  releaseServo();
  state = ST_IDLE;
  activeIdx = -1;
}

// ---------- time ----------
void trySyncNTP() {
  if (ntpSynced || WiFi.status() != WL_CONNECTED) return;
  configTime(GMT_OFFSET_SEC, 0, "pool.ntp.org", "time.google.com");
  struct tm t;
  if (getLocalTime(&t, 3000)) {
    rtc.adjust(DateTime(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                        t.tm_hour, t.tm_min, t.tm_sec));
    ntpSynced = true;
    logEvent("RTC synced from NTP");
  }
}

// ---------- web ----------
#define AUTH() if (!server.authenticate(WEB_USER, WEB_PASS)) return server.requestAuthentication()

const char* stateName() {
  return state == ST_IDLE ? "IDLE" : state == ST_ALERTING ? "ALERTING" : "OPEN";
}

void hRoot()   { AUTH(); server.send_P(200, "text/html", DASH_HTML); }

void hStatus() {
  AUTH();
  DateTime n = rtc.now();
  char b[160];
  snprintf(b, sizeof(b),
    "{\"time\":\"%02d:%02d:%02d\",\"date\":\"%04d-%02d-%02d\",\"state\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"active\":\"%s\"}",
    n.hour(), n.minute(), n.second(), n.year(), n.month(), n.day(),
    stateName(), WiFi.localIP().toString().c_str(), WiFi.RSSI(),
    (activeIdx >= 0 && state == ST_ALERTING) ? alarms[activeIdx].label : "");
  server.send(200, "application/json", b);
}

void hSchedGet() {
  AUTH();
  String o = "[";
  for (int i = 0; i < MAX_ALARMS; i++) {
    Alarm& a = alarms[i];
    char b[140];
    snprintf(b, sizeof(b), "%s{\"i\":%d,\"en\":%d,\"h\":%d,\"m\":%d,\"slot\":%d,\"type\":%d,\"label\":\"%s\"}",
             i ? "," : "", i, a.en, a.h, a.m, a.slot, a.type, a.label);
    o += b;
  }
  o += "]";
  server.send(200, "application/json", o);
}

void hSchedSet() {
  AUTH();
  int i = server.arg("i").toInt();
  if (i < 0 || i >= MAX_ALARMS) return server.send(400, "text/plain", "bad index");
  Alarm& a = alarms[i];
  a.en   = server.arg("en") == "1";
  a.h    = constrain(server.arg("h").toInt(), 0, 23);
  a.m    = constrain(server.arg("m").toInt(), 0, 59);
  a.slot = constrain(server.arg("slot").toInt(), 0, MAX_ALARMS - 1);
  a.type = server.arg("type").toInt() ? 1 : 0;
  String l = server.arg("label");
  l.replace("\"", ""); l.replace("\\", "");        // keep JSON safe
  strncpy(a.label, l.c_str(), 16); a.label[16] = 0;
  lastFired[i] = -1;
  saveAlarms();
  logEvent("Schedule updated");
  server.send(200, "text/plain", "ok");
}

void hLog() {
  AUTH();
  String o = "[";
  for (int k = 0; k < logCount; k++) {
    int idx = (logHead - 1 - k + 60) % 30;       // newest first
    DateTime d(logbuf[idx].ts);
    char b[110];
    snprintf(b, sizeof(b), "%s{\"t\":\"%04d-%02d-%02d %02d:%02d\",\"msg\":\"%s\"}",
             k ? "," : "", d.year(), d.month(), d.day(), d.hour(), d.minute(), logbuf[idx].msg);
    o += b;
  }
  o += "]";
  server.send(200, "application/json", o);
}

void hAck()  { AUTH(); acknowledge(true); server.send(200, "text/plain", "ok"); }

void hSetTime() {
  AUTH();
  // epoch must be LOCAL time seconds (browser sends it)
  uint32_t e = strtoul(server.arg("epoch").c_str(), NULL, 10);
  if (e < 1700000000UL) return server.send(400, "text/plain", "bad epoch");
  rtc.adjust(DateTime(e));
  logEvent("RTC set from browser");
  server.send(200, "text/plain", "ok");
}

void hTest() {
  AUTH();
  if (!ENABLE_TEST_ENDPOINT || state != ST_IDLE)
    return server.send(403, "text/plain", "not allowed now");
  int s = constrain(server.arg("slot").toInt(), 0, MAX_ALARMS - 1);
  moveServo(s * SLOT_ANGLE_STEP); delay(1500);
  moveServo(PARK_ANGLE); releaseServo();
  logEvent("Servo test");
  server.send(200, "text/plain", "ok");
}

// ---------- setup / loop ----------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BUTTON, INPUT_PULLUP); pinMode(PIN_LIMIT, INPUT_PULLUP);
  led(false);
  for (int i = 0; i < MAX_ALARMS; i++) lastFired[i] = -1;

  Wire.begin(PIN_SDA, PIN_SCL);
  lcd.init(); lcd.backlight();
  showMsg("Booting...");

  if (!rtc.begin()) { showMsg("RTC ERROR", "Check wiring"); while (1) delay(1000); }
  if (rtc.lostPower()) rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));

  ESP32PWM::allocateTimer(0);
  moveServo(PARK_ANGLE); releaseServo();

  prefs.begin("disp", false);
  loadAlarms();

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(250);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());
    trySyncNTP();
  } else Serial.println("Offline mode");

  server.on("/", hRoot);
  server.on("/api/status", hStatus);
  server.on("/api/schedule", HTTP_GET, hSchedGet);
  server.on("/api/schedule", HTTP_POST, hSchedSet);
  server.on("/api/log", hLog);
  server.on("/api/ack", HTTP_POST, hAck);
  server.on("/api/settime", HTTP_POST, hSetTime);
  server.on("/api/test", HTTP_POST, hTest);
  server.begin();

  logEvent("System started");
  led(true); delay(300); led(false);
}

bool buttonPressed() {                      // debounced falling edge
  static bool last = HIGH; static unsigned long t = 0;
  bool now = digitalRead(PIN_BUTTON);
  bool pressed = false;
  if (last == HIGH && now == LOW && millis() - t > 60) { pressed = true; t = millis(); }
  last = now;
  return pressed;
}

void loop() {
  server.handleClient();
  if (buttonPressed()) acknowledge(false);

  unsigned long ms = millis();

  // alert pattern (no buzzer): LED + LCD backlight flash, 250 ms on / 250 ms off
  if (state == ST_ALERTING) {
    bool on = (ms % 500) < 250;
    led(on);
    if (on) lcd.backlight(); else lcd.noBacklight();
    if (ms - alertStart > ALERT_WINDOW_MS) {
      led(false); lcd.backlight();
      char b[48]; snprintf(b, sizeof(b), "MISSED: %s", alarms[activeIdx].label);
      logEvent(b);
      notify(String("MISSED: ") + alarms[activeIdx].label);
      state = ST_IDLE; activeIdx = -1;
    }
  }

  if (state == ST_OPEN && ms > openUntil) closeCompartment();

  // 1-second tick: display + schedule check
  if (ms - lastTick >= 1000) {
    lastTick = ms;
    DateTime n = rtc.now();

    if (state == ST_IDLE) {
      int key = n.month() * 31 + n.day();
      for (int i = 0; i < MAX_ALARMS; i++) {
        if (alarms[i].en && alarms[i].h == n.hour() && alarms[i].m == n.minute()
            && lastFired[i] != key) {
          lastFired[i] = key;
          startAlert(i);
          break;
        }
      }
    }

    char l1[17], l2[17];
    snprintf(l1, sizeof(l1), "%02d:%02d:%02d %02d/%02d  ",
             n.hour(), n.minute(), n.second(), n.day(), n.month());
    if (state == ST_ALERTING)      snprintf(l2, sizeof(l2), "%-16s", alarms[activeIdx].label);
    else if (state == ST_OPEN)     snprintf(l2, sizeof(l2), "%-16s", "Take your dose");
    else if (WiFi.status() == WL_CONNECTED) snprintf(l2, sizeof(l2), "%-16s", WiFi.localIP().toString().c_str());
    else                           snprintf(l2, sizeof(l2), "%-16s", "Offline");
    lcd.setCursor(0, 0); lcd.print(l1);
    lcd.setCursor(0, 1); lcd.print(l2);

    if (WiFi.status() != WL_CONNECTED && ms - lastWifiTry > 30000) {
      lastWifiTry = ms; WiFi.reconnect();
    }
    trySyncNTP();
  }
}
