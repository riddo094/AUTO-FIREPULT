<<<<<<< HEAD
// firepult_main.ino -- ESP32 utama (Arduino IDE)
// Stepper (A4988/DRV8825): RELOAD (tarik pegas) & FIRE (lepas kunci).
// Perintah dari kamera via UART2: "FLAME", "FIRE", "RELOAD", "AUTO".
// Board: "ESP32 Dev Module". Library bawaan core ESP32 (WiFi, WebServer, HTTPClient).

#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

// ================== KONFIGURASI ==================
#define STEP_PIN 26
#define DIR_PIN  27
#define EN_PIN   25            // aktif LOW

const long RELOAD_STEPS = 1600;   // SESUAIKAN dengan gear & pegas
const long FIRE_STEPS   = 400;    // SESUAIKAN
const int  RELOAD_DIR   = 1;
const int  FIRE_DIR     = 0;
const int  RELOAD_DELAY_US = 900; // reload lambat (torsi besar)
const int  FIRE_DELAY_US   = 300; // fire cepat

const char* AP_SSID = "AutoFirePult-ESP";
const char* AP_PASS = "12345678";
#include "secrets.h"   // WIFI_SSID, WIFI_PASS, DASH_URL, DASH_KEY (file ini TIDAK ikut GitHub)
const unsigned long REPORT_EVERY_MS = 5000;

// UART2 ke kamera: RX2=GPIO16 (dari TX kamera), TX2=GPIO17 (ke RX kamera). GND disatukan!
#define UART_RX 16
#define UART_TX 17

// ================== STATE ==================
bool ready = false;      // true = pegas sudah ditarik & terkunci
bool busy = false;
bool autoMode = true;    // setelah tembak otomatis reload
bool flameDetected = false;
unsigned long fireCount = 0;
unsigned long lastReport = 0;

WebServer server(80);

void moveSteps(long steps, int dir, int delayUs) {
  digitalWrite(EN_PIN, LOW);
  digitalWrite(DIR_PIN, dir);
  delay(2);
  for (long i = 0; i < steps; i++) {
    digitalWrite(STEP_PIN, HIGH);
    delayMicroseconds(delayUs);
    digitalWrite(STEP_PIN, LOW);
    delayMicroseconds(delayUs);
    if ((i & 0xFF) == 0) yield();   // beri napas ke WiFi
  }
  digitalWrite(EN_PIN, HIGH);       // matikan driver (hapus jika butuh holding torque)
}

void report() {
  if (strlen(DASH_URL) == 0) { Serial.println("Lapor dilewati: DASH_URL kosong di secrets.h"); return; }
  if (WiFi.status() != WL_CONNECTED) { Serial.println("Lapor dilewati: WiFi belum terhubung"); return; }
  HTTPClient http;
  WiFiClientSecure secure;
  http.setTimeout(3000);
  if (String(DASH_URL).startsWith("https")) { secure.setInsecure(); http.begin(secure, DASH_URL); }
  else http.begin(DASH_URL);
  http.addHeader("Content-Type", "application/json");
  if (strlen(DASH_KEY) > 0) http.addHeader("X-Key", DASH_KEY);
  String body = String("{\"state\":\"") + (ready ? "READY" : "EMPTY") +
                "\",\"auto\":" + (autoMode ? "true" : "false") +
                ",\"flame\":" + (flameDetected ? "true" : "false") +
                ",\"fire_count\":" + fireCount +
                ",\"uptime_s\":" + (millis() / 1000) + "}";
  int code = http.POST(body);
  Serial.print("Lapor dashboard -> ");
  if (code > 0) Serial.println(code);                       // 200 = sukses, 401 = DASH_KEY salah
  else Serial.println(http.errorToString(code));            // gagal koneksi/TLS
  http.end();
}

String doReload() {
  if (busy || ready) return "Sudah READY / sibuk";
  busy = true;
  Serial.println("RELOAD...");
  moveSteps(RELOAD_STEPS, RELOAD_DIR, RELOAD_DELAY_US);
  ready = true;
  busy = false;
  Serial.println("READY");
  return "RELOAD selesai -> READY";
}

String doFire() {
  if (busy) return "Sibuk";
  if (!ready) return "Belum RELOAD!";
  busy = true;
  Serial.println("FIRE!");
  moveSteps(FIRE_STEPS, FIRE_DIR, FIRE_DELAY_US);
  ready = false;
  busy = false;
  fireCount++;
  report();
  return "FIRE selesai";
}

String handleCmd(String cmd) {
  cmd.trim();
  cmd.toUpperCase();
  if (cmd == "FLAME") {
    flameDetected = true;
    report();
    String r = doFire();
    flameDetected = false;
    return r;
  }
  if (cmd == "RELOAD") return doReload();
  if (cmd == "FIRE") return doFire();
  if (cmd == "AUTO") { autoMode = !autoMode; return String("AUTO ") + (autoMode ? "ON" : "OFF"); }
  return "Perintah tidak dikenal";
}

// ================== WEB ==================
String page() {
  String s = "<!DOCTYPE html><html><head><meta name=viewport content='width=device-width,initial-scale=1'>"
             "<style>body{font-family:sans-serif;text-align:center;background:#111;color:#eee}"
             "a{display:block;margin:16px auto;padding:22px;width:80%;border-radius:12px;color:#fff;"
             "font-size:24px;text-decoration:none}</style></head><body><h2>Auto Fire Pult</h2>";
  s += String("<p>State: <b>") + (ready ? "READY" : "EMPTY") + "</b> | Auto: <b>" +
       (autoMode ? "ON" : "OFF") + "</b> | Tembakan: <b>" + fireCount + "</b></p>";
  s += "<a style='background:#2563eb' href='/reload'>RELOAD</a>"
       "<a style='background:#dc2626' href='/fire'>FIRE</a>"
       "<a style='background:#16a34a' href='/auto'>AUTO ON/OFF</a></body></html>";
  return s;
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, UART_RX, UART_TX);

  pinMode(STEP_PIN, OUTPUT);
  pinMode(DIR_PIN, OUTPUT);
  pinMode(EN_PIN, OUTPUT);
  digitalWrite(EN_PIN, HIGH);

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.print("AP: http://"); Serial.println(WiFi.softAPIP());
  if (strlen(WIFI_SSID) > 0) {
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) delay(500);
    Serial.println(WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "WiFi gagal");
  }

  server.on("/", []() { server.send(200, "text/html", page()); });
  server.on("/reload", []() { handleCmd("RELOAD"); server.send(200, "text/html", page()); });
  server.on("/fire",   []() { handleCmd("FIRE");   server.send(200, "text/html", page()); });
  server.on("/auto",   []() { handleCmd("AUTO");   server.send(200, "text/html", page()); });
  server.begin();

  doReload();   // siapkan pegas saat menyala
}

void loop() {
  server.handleClient();

  if (Serial2.available()) {
    String line = Serial2.readStringUntil('\n');
    if (line.length()) Serial2.println(handleCmd(line));
  }

  if (autoMode && !ready && !busy) doReload();

  if (millis() - lastReport > REPORT_EVERY_MS) {
    report();
    lastReport = millis();
  }
}
=======
// firepult_main.ino -- ESP32 utama (Arduino IDE)
// Stepper (A4988/DRV8825): RELOAD (tarik pegas) & FIRE (lepas kunci).
// Perintah dari kamera via UART2: "FLAME", "FIRE", "RELOAD", "AUTO".
// Board: "ESP32 Dev Module". Library bawaan core ESP32 (WiFi, WebServer, HTTPClient).

#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

// ================== KONFIGURASI ==================
#define STEP_PIN 26
#define DIR_PIN  27
#define EN_PIN   25            // aktif LOW

const long RELOAD_STEPS = 1600;   // SESUAIKAN dengan gear & pegas
const long FIRE_STEPS   = 400;    // SESUAIKAN
const int  RELOAD_DIR   = 1;
const int  FIRE_DIR     = 0;
const int  RELOAD_DELAY_US = 900; // reload lambat (torsi besar)
const int  FIRE_DELAY_US   = 300; // fire cepat

const char* AP_SSID = "AutoFirePult-ESP";
const char* AP_PASS = "12345678";
#include "secrets.h"   // WIFI_SSID, WIFI_PASS, DASH_URL, DASH_KEY (file ini TIDAK ikut GitHub)
const unsigned long REPORT_EVERY_MS = 5000;

// UART2 ke kamera: RX2=GPIO16 (dari TX kamera), TX2=GPIO17 (ke RX kamera). GND disatukan!
#define UART_RX 16
#define UART_TX 17

// ================== STATE ==================
bool ready = false;      // true = pegas sudah ditarik & terkunci
bool busy = false;
bool autoMode = true;    // setelah tembak otomatis reload
bool flameDetected = false;
unsigned long fireCount = 0;
unsigned long lastReport = 0;

WebServer server(80);

void moveSteps(long steps, int dir, int delayUs) {
  digitalWrite(EN_PIN, LOW);
  digitalWrite(DIR_PIN, dir);
  delay(2);
  for (long i = 0; i < steps; i++) {
    digitalWrite(STEP_PIN, HIGH);
    delayMicroseconds(delayUs);
    digitalWrite(STEP_PIN, LOW);
    delayMicroseconds(delayUs);
    if ((i & 0xFF) == 0) yield();   // beri napas ke WiFi
  }
  digitalWrite(EN_PIN, HIGH);       // matikan driver (hapus jika butuh holding torque)
}

void report() {
  if (strlen(DASH_URL) == 0) { Serial.println("Lapor dilewati: DASH_URL kosong di secrets.h"); return; }
  if (WiFi.status() != WL_CONNECTED) { Serial.println("Lapor dilewati: WiFi belum terhubung"); return; }
  HTTPClient http;
  WiFiClientSecure secure;
  http.setTimeout(3000);
  if (String(DASH_URL).startsWith("https")) { secure.setInsecure(); http.begin(secure, DASH_URL); }
  else http.begin(DASH_URL);
  http.addHeader("Content-Type", "application/json");
  if (strlen(DASH_KEY) > 0) http.addHeader("X-Key", DASH_KEY);
  String body = String("{\"state\":\"") + (ready ? "READY" : "EMPTY") +
                "\",\"auto\":" + (autoMode ? "true" : "false") +
                ",\"flame\":" + (flameDetected ? "true" : "false") +
                ",\"fire_count\":" + fireCount +
                ",\"uptime_s\":" + (millis() / 1000) + "}";
  int code = http.POST(body);
  Serial.print("Lapor dashboard -> ");
  if (code > 0) Serial.println(code);                       // 200 = sukses, 401 = DASH_KEY salah
  else Serial.println(http.errorToString(code));            // gagal koneksi/TLS
  http.end();
}

String doReload() {
  if (busy || ready) return "Sudah READY / sibuk";
  busy = true;
  Serial.println("RELOAD...");
  moveSteps(RELOAD_STEPS, RELOAD_DIR, RELOAD_DELAY_US);
  ready = true;
  busy = false;
  Serial.println("READY");
  return "RELOAD selesai -> READY";
}

String doFire() {
  if (busy) return "Sibuk";
  if (!ready) return "Belum RELOAD!";
  busy = true;
  Serial.println("FIRE!");
  moveSteps(FIRE_STEPS, FIRE_DIR, FIRE_DELAY_US);
  ready = false;
  busy = false;
  fireCount++;
  report();
  return "FIRE selesai";
}

String handleCmd(String cmd) {
  cmd.trim();
  cmd.toUpperCase();
  if (cmd == "FLAME") {
    flameDetected = true;
    report();
    String r = doFire();
    flameDetected = false;
    return r;
  }
  if (cmd == "RELOAD") return doReload();
  if (cmd == "FIRE") return doFire();
  if (cmd == "AUTO") { autoMode = !autoMode; return String("AUTO ") + (autoMode ? "ON" : "OFF"); }
  return "Perintah tidak dikenal";
}

// ================== WEB ==================
String page() {
  String s = "<!DOCTYPE html><html><head><meta name=viewport content='width=device-width,initial-scale=1'>"
             "<style>body{font-family:sans-serif;text-align:center;background:#111;color:#eee}"
             "a{display:block;margin:16px auto;padding:22px;width:80%;border-radius:12px;color:#fff;"
             "font-size:24px;text-decoration:none}</style></head><body><h2>Auto Fire Pult</h2>";
  s += String("<p>State: <b>") + (ready ? "READY" : "EMPTY") + "</b> | Auto: <b>" +
       (autoMode ? "ON" : "OFF") + "</b> | Tembakan: <b>" + fireCount + "</b></p>";
  s += "<a style='background:#2563eb' href='/reload'>RELOAD</a>"
       "<a style='background:#dc2626' href='/fire'>FIRE</a>"
       "<a style='background:#16a34a' href='/auto'>AUTO ON/OFF</a></body></html>";
  return s;
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, UART_RX, UART_TX);

  pinMode(STEP_PIN, OUTPUT);
  pinMode(DIR_PIN, OUTPUT);
  pinMode(EN_PIN, OUTPUT);
  digitalWrite(EN_PIN, HIGH);

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.print("AP: http://"); Serial.println(WiFi.softAPIP());
  if (strlen(WIFI_SSID) > 0) {
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) delay(500);
    Serial.println(WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "WiFi gagal");
  }

  server.on("/", []() { server.send(200, "text/html", page()); });
  server.on("/reload", []() { handleCmd("RELOAD"); server.send(200, "text/html", page()); });
  server.on("/fire",   []() { handleCmd("FIRE");   server.send(200, "text/html", page()); });
  server.on("/auto",   []() { handleCmd("AUTO");   server.send(200, "text/html", page()); });
  server.begin();

  doReload();   // siapkan pegas saat menyala
}

void loop() {
  server.handleClient();

  if (Serial2.available()) {
    String line = Serial2.readStringUntil('\n');
    if (line.length()) Serial2.println(handleCmd(line));
  }

  if (autoMode && !ready && !busy) doReload();

  if (millis() - lastReport > REPORT_EVERY_MS) {
    report();
    lastReport = millis();
  }
}
>>>>>>> ea4c62050922231b50725a5223f7da5fd06f83f5
