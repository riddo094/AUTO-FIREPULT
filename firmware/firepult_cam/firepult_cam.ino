<<<<<<< HEAD
// firepult_cam.ino -- Kamera deteksi api (Arduino IDE)
// Pin kamera di bawah = AI-Thinker ESP32-CAM. Untuk DFRobot ESP32-S3 AI Camera,
// ganti blok pin (PWDN..PCLK) sesuai dokumentasi DFRobot, dan pilih board S3 yang sesuai.
// Board: "AI Thinker ESP32-CAM" (aktifkan PSRAM). Kirim "FLAME\n" ke ESP32 utama via UART1.
// Wiring: kamera GPIO14 (TX) -> ESP32 utama GPIO16 ; kamera GPIO15 (RX) <- GPIO17 ; GND disatukan.

#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h>

// WiFi untuk melihat kamera di dashboard (samakan dengan jaringan ESP32 utama/PC)
#include "secrets.h"   // WIFI_SSID, WIFI_PASS (tidak ikut GitHub)
WebServer server(80);
float lastRatio = 0;

#define PWDN_GPIO_NUM    32
#define RESET_GPIO_NUM   -1
#define XCLK_GPIO_NUM     0
#define SIOD_GPIO_NUM    26
#define SIOC_GPIO_NUM    27
#define Y9_GPIO_NUM      35
#define Y8_GPIO_NUM      34
#define Y7_GPIO_NUM      39
#define Y6_GPIO_NUM      36
#define Y5_GPIO_NUM      21
#define Y4_GPIO_NUM      19
#define Y3_GPIO_NUM      18
#define Y2_GPIO_NUM       5
#define VSYNC_GPIO_NUM   25
#define HREF_GPIO_NUM    23
#define PCLK_GPIO_NUM    22

#define UART_TX 14
#define UART_RX 15

// ---- Parameter deteksi api (tuning dengan api sungguhan/lilin) ----
const int   R_MIN = 200;
const int   R_G_MARGIN = 40;
const int   G_B_MARGIN = 30;
const int   BRIGHT_MIN = 150;
const float RATIO_TRIGGER = 0.015;   // >1.5% piksel mirip api
const int   CONFIRM_FRAMES = 3;
const unsigned long COOLDOWN_MS = 20000;
const int   PIXEL_STEP = 3;

int streak = 0;
unsigned long lastFire = 0;
bool firedOnce = false;

float flameRatio(camera_fb_t *fb) {
  size_t n = fb->len / 2;
  uint32_t hit = 0, total = 0;
  for (size_t i = 0; i < n; i += PIXEL_STEP) {
    // RGB565, byte order dari esp32-camera: high byte dulu
    uint16_t v = ((uint16_t)fb->buf[2 * i] << 8) | fb->buf[2 * i + 1];
    int r = ((v >> 11) & 0x1F) << 3;
    int g = ((v >> 5) & 0x3F) << 2;
    int b = (v & 0x1F) << 3;
    total++;
    if (r >= R_MIN && (r - g) >= R_G_MARGIN && (g - b) >= G_B_MARGIN &&
        (r + g + b) / 3 >= BRIGHT_MIN) hit++;
  }
  return total ? (float)hit / total : 0;
}

void handleSnapshot() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { server.send(503, "text/plain", "kamera sibuk"); return; }
  uint8_t *jpg = nullptr; size_t jlen = 0;
  bool ok = frame2jpg(fb, 80, &jpg, &jlen);   // RGB565 -> JPEG
  esp_camera_fb_return(fb);
  if (!ok) { server.send(500, "text/plain", "gagal encode"); return; }
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "image/jpeg", (const char*)jpg, jlen);
  free(jpg);
}

void handleStatus() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", String("{\"ratio\":") + String(lastRatio, 4) +
              ",\"trigger\":" + String(RATIO_TRIGGER, 4) + "}");
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200, SERIAL_8N1, UART_RX, UART_TX);

  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM;  c.pin_d1 = Y3_GPIO_NUM;  c.pin_d2 = Y4_GPIO_NUM;  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;  c.pin_d5 = Y7_GPIO_NUM;  c.pin_d6 = Y8_GPIO_NUM;  c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM;  c.pin_pclk = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM; c.pin_href = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM; c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn = PWDN_GPIO_NUM;  c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_RGB565;
  c.frame_size = FRAMESIZE_QQVGA;      // 160x120
  c.fb_count = 1;
  c.grab_mode = CAMERA_GRAB_LATEST;

  if (esp_camera_init(&c) != ESP_OK) {
    Serial.println("Kamera gagal init!");
    while (true) delay(1000);
  }
  Serial.println("Kamera deteksi api siap");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++) delay(500);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Kamera web: http://"); Serial.println(WiFi.localIP());
  } else {
    Serial.println("WiFi kamera gagal (deteksi api tetap jalan)");
  }
  server.on("/snapshot.jpg", handleSnapshot);
  server.on("/status", handleStatus);
  server.begin();
}

void loop() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { delay(100); server.handleClient(); return; }
  float ratio = flameRatio(fb);
  lastRatio = ratio;
  esp_camera_fb_return(fb);

  streak = (ratio > RATIO_TRIGGER) ? streak + 1 : 0;

  if (streak >= CONFIRM_FRAMES && (!firedOnce || millis() - lastFire > COOLDOWN_MS)) {
    Serial.printf("API TERDETEKSI, rasio=%.3f\n", ratio);
    Serial1.println("FLAME");
    lastFire = millis();
    firedOnce = true;
    streak = 0;
  }
  unsigned long t = millis();
  while (millis() - t < 150) { server.handleClient(); delay(2); }
}
=======
// firepult_cam.ino -- Kamera deteksi api (Arduino IDE)
// Pin kamera di bawah = AI-Thinker ESP32-CAM. Untuk DFRobot ESP32-S3 AI Camera,
// ganti blok pin (PWDN..PCLK) sesuai dokumentasi DFRobot, dan pilih board S3 yang sesuai.
// Board: "AI Thinker ESP32-CAM" (aktifkan PSRAM). Kirim "FLAME\n" ke ESP32 utama via UART1.
// Wiring: kamera GPIO14 (TX) -> ESP32 utama GPIO16 ; kamera GPIO15 (RX) <- GPIO17 ; GND disatukan.

#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h>

// WiFi untuk melihat kamera di dashboard (samakan dengan jaringan ESP32 utama/PC)
#include "secrets.h"   // WIFI_SSID, WIFI_PASS (tidak ikut GitHub)
WebServer server(80);
float lastRatio = 0;

#define PWDN_GPIO_NUM    32
#define RESET_GPIO_NUM   -1
#define XCLK_GPIO_NUM     0
#define SIOD_GPIO_NUM    26
#define SIOC_GPIO_NUM    27
#define Y9_GPIO_NUM      35
#define Y8_GPIO_NUM      34
#define Y7_GPIO_NUM      39
#define Y6_GPIO_NUM      36
#define Y5_GPIO_NUM      21
#define Y4_GPIO_NUM      19
#define Y3_GPIO_NUM      18
#define Y2_GPIO_NUM       5
#define VSYNC_GPIO_NUM   25
#define HREF_GPIO_NUM    23
#define PCLK_GPIO_NUM    22

#define UART_TX 14
#define UART_RX 15

// ---- Parameter deteksi api (tuning dengan api sungguhan/lilin) ----
const int   R_MIN = 200;
const int   R_G_MARGIN = 40;
const int   G_B_MARGIN = 30;
const int   BRIGHT_MIN = 150;
const float RATIO_TRIGGER = 0.015;   // >1.5% piksel mirip api
const int   CONFIRM_FRAMES = 3;
const unsigned long COOLDOWN_MS = 20000;
const int   PIXEL_STEP = 3;

int streak = 0;
unsigned long lastFire = 0;
bool firedOnce = false;

float flameRatio(camera_fb_t *fb) {
  size_t n = fb->len / 2;
  uint32_t hit = 0, total = 0;
  for (size_t i = 0; i < n; i += PIXEL_STEP) {
    // RGB565, byte order dari esp32-camera: high byte dulu
    uint16_t v = ((uint16_t)fb->buf[2 * i] << 8) | fb->buf[2 * i + 1];
    int r = ((v >> 11) & 0x1F) << 3;
    int g = ((v >> 5) & 0x3F) << 2;
    int b = (v & 0x1F) << 3;
    total++;
    if (r >= R_MIN && (r - g) >= R_G_MARGIN && (g - b) >= G_B_MARGIN &&
        (r + g + b) / 3 >= BRIGHT_MIN) hit++;
  }
  return total ? (float)hit / total : 0;
}

void handleSnapshot() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { server.send(503, "text/plain", "kamera sibuk"); return; }
  uint8_t *jpg = nullptr; size_t jlen = 0;
  bool ok = frame2jpg(fb, 80, &jpg, &jlen);   // RGB565 -> JPEG
  esp_camera_fb_return(fb);
  if (!ok) { server.send(500, "text/plain", "gagal encode"); return; }
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "image/jpeg", (const char*)jpg, jlen);
  free(jpg);
}

void handleStatus() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", String("{\"ratio\":") + String(lastRatio, 4) +
              ",\"trigger\":" + String(RATIO_TRIGGER, 4) + "}");
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200, SERIAL_8N1, UART_RX, UART_TX);

  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM;  c.pin_d1 = Y3_GPIO_NUM;  c.pin_d2 = Y4_GPIO_NUM;  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;  c.pin_d5 = Y7_GPIO_NUM;  c.pin_d6 = Y8_GPIO_NUM;  c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM;  c.pin_pclk = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM; c.pin_href = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM; c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn = PWDN_GPIO_NUM;  c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_RGB565;
  c.frame_size = FRAMESIZE_QQVGA;      // 160x120
  c.fb_count = 1;
  c.grab_mode = CAMERA_GRAB_LATEST;

  if (esp_camera_init(&c) != ESP_OK) {
    Serial.println("Kamera gagal init!");
    while (true) delay(1000);
  }
  Serial.println("Kamera deteksi api siap");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++) delay(500);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Kamera web: http://"); Serial.println(WiFi.localIP());
  } else {
    Serial.println("WiFi kamera gagal (deteksi api tetap jalan)");
  }
  server.on("/snapshot.jpg", handleSnapshot);
  server.on("/status", handleStatus);
  server.begin();
}

void loop() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { delay(100); server.handleClient(); return; }
  float ratio = flameRatio(fb);
  lastRatio = ratio;
  esp_camera_fb_return(fb);

  streak = (ratio > RATIO_TRIGGER) ? streak + 1 : 0;

  if (streak >= CONFIRM_FRAMES && (!firedOnce || millis() - lastFire > COOLDOWN_MS)) {
    Serial.printf("API TERDETEKSI, rasio=%.3f\n", ratio);
    Serial1.println("FLAME");
    lastFire = millis();
    firedOnce = true;
    streak = 0;
  }
  unsigned long t = millis();
  while (millis() - t < 150) { server.handleClient(); delay(2); }
}
>>>>>>> ea4c62050922231b50725a5223f7da5fd06f83f5
