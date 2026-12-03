/*
  firepult_cam_s3.ino

  DFRobot ESP32-S3 AI Camera V1.1 (OV3660)
  - Live preview melalui WiFi (HTTP polling JPEG) di /capture
  - Deteksi indikasi api berdasarkan warna pada frame RGB565
  - Mengirim "FLAME\n" melalui UART ke ESP32 utama

  UART:
    Kamera GPIO44 (TX) -> MAIN GPIO16 (RX2)
    Kamera GPIO43 (RX) <- MAIN GPIO17 (TX2)
    Kamera GND         -- MAIN GND

  WiFi diisi di secrets.h (tidak ikut GitHub).
*/

#include "esp_camera.h"
#include "img_converters.h"
#include <WiFi.h>
#include <WebServer.h>
#include "secrets.h"   // WIFI_SSID, WIFI_PASS

#define PWDN_GPIO_NUM     -1
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      5

#define Y9_GPIO_NUM        4
#define Y8_GPIO_NUM        6
#define Y7_GPIO_NUM        7
#define Y6_GPIO_NUM       14
#define Y5_GPIO_NUM       17
#define Y4_GPIO_NUM       21
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM       16

#define VSYNC_GPIO_NUM     1
#define HREF_GPIO_NUM      2
#define PCLK_GPIO_NUM     15

#define SIOD_GPIO_NUM      8
#define SIOC_GPIO_NUM      9

#define UART_CAM_RX 43
#define UART_CAM_TX 44
#define UART_BAUD   115200

const int R_MIN = 200;
const int R_G_MARGIN = 40;
const int G_B_MARGIN = 30;
const int BRIGHT_MIN = 150;

const float RATIO_TRIGGER = 0.015f; // 1.5% piksel memenuhi kriteria
const int CONFIRM_FRAMES = 3;
const unsigned long COOLDOWN_MS = 20000;
const int PIXEL_STEP = 3;

int streak = 0;
unsigned long lastFire = 0;
bool firedOnce = false;

WebServer server(80);

bool initCamera() {
  camera_config_t config = {};

  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;

  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;

  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;

  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;

  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;

  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size = FRAMESIZE_QVGA; // 320 x 240
  config.jpeg_quality = 12;

  if (psramFound()) {
    config.fb_count = 2;
    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.grab_mode = CAMERA_GRAB_LATEST;
    Serial.println("PSRAM detected!");
  } else {
    config.fb_count = 1;
    config.fb_location = CAMERA_FB_IN_DRAM;
    config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    Serial.println("PSRAM not detected!");
  }

  Serial.println("Initializing OV3660...");
  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera failed: 0x%x\n", err);
    return false;
  }

  sensor_t* sensor = esp_camera_sensor_get();
  if (sensor != nullptr && sensor->id.PID == OV3660_PID) {
    Serial.println("OV3660 detected!");
    sensor->set_vflip(sensor, 1);
    sensor->set_brightness(sensor, 1);
    sensor->set_saturation(sensor, -2);
  }

  Serial.println("Camera initialized successfully!");
  return true;
}

float flameRatio(camera_fb_t* fb) {
  if (fb == nullptr || fb->format != PIXFORMAT_RGB565) return 0.0f;

  size_t pixelCount = fb->len / 2;
  uint32_t hit = 0;
  uint32_t total = 0;

  for (size_t i = 0; i < pixelCount; i += PIXEL_STEP) {
    uint16_t value = ((uint16_t)fb->buf[2 * i] << 8) | (uint16_t)fb->buf[2 * i + 1];
    int r = ((value >> 11) & 0x1F) << 3;
    int g = ((value >> 5) & 0x3F) << 2;
    int b = (value & 0x1F) << 3;
    total++;
    if (r >= R_MIN && (r - g) >= R_G_MARGIN && (g - b) >= G_B_MARGIN &&
        ((r + g + b) / 3) >= BRIGHT_MIN) {
      hit++;
    }
  }
  return total > 0 ? (float)hit / (float)total : 0.0f;
}

void processFlameDetection(camera_fb_t* fb) {
  float ratio = flameRatio(fb);
  streak = (ratio > RATIO_TRIGGER) ? streak + 1 : 0;

  bool cooldownFinished = (!firedOnce || (millis() - lastFire >= COOLDOWN_MS));
  if (streak >= CONFIRM_FRAMES && cooldownFinished) {
    Serial.printf("API TERDETEKSI, rasio=%.3f\n", ratio);
    Serial1.println("FLAME");
    Serial1.flush();
    lastFire = millis();
    firedOnce = true;
    streak = 0;
  }
}

void handleRoot() {
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html>
  <head>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>AUTO-FIREPULT Camera</title>
    <style>
      body { background:#101820; color:white; font-family:Arial,sans-serif; text-align:center; margin:0; padding:20px; }
      h2 { color:#00d4aa; }
      .camera-box { max-width:800px; margin:20px auto; background:#202b36; padding:12px; border-radius:12px; }
      img { width:100%; height:auto; border-radius:8px; }
      .status { color:#00d4aa; margin-top:15px; }
      .note { color:#aab7c4; font-size:13px; }
    </style>
  </head>
  <body>
    <h2>AUTO-FIREPULT</h2>
    <p>DFRobot ESP32-S3 AI Camera - OV3660</p>
    <div class="camera-box"><img id="camera" alt="Camera Preview"></div>
    <p class="status">Camera preview aktif</p>
    <p class="note">Deteksi api berjalan pada ESP32-S3.</p>
    <script>
      const cameraImage = document.getElementById("camera");
      function loadNextFrame() {
        cameraImage.onload = () => setTimeout(loadNextFrame, 120);
        cameraImage.onerror = () => setTimeout(loadNextFrame, 700);
        cameraImage.src = "/capture?t=" + Date.now();
      }
      loadNextFrame();
    </script>
  </body>
  </html>
  )rawliteral";
  server.send(200, "text/html", html);
}

// Satu frame JPEG untuk preview; tidak memblokir deteksi di loop().
void handleCapture() {
  camera_fb_t* fb = esp_camera_fb_get();
  if (fb == nullptr) { server.send(503, "text/plain", "Camera capture failed"); return; }

  uint8_t* jpgBuffer = nullptr;
  size_t jpgLength = 0;
  bool converted = frame2jpg(fb, 80, &jpgBuffer, &jpgLength);
  esp_camera_fb_return(fb);

  if (!converted || jpgBuffer == nullptr || jpgLength == 0) {
    if (jpgBuffer != nullptr) free(jpgBuffer);
    server.send(500, "text/plain", "JPEG conversion failed");
    return;
  }

  server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.setContentLength(jpgLength);
  server.send(200, "image/jpeg", "");
  server.sendContent((const char*)jpgBuffer, jpgLength);
  free(jpgBuffer);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial1.begin(UART_BAUD, SERIAL_8N1, UART_CAM_RX, UART_CAM_TX);

  Serial.println();
  Serial.println("AUTO-FIREPULT - DFRobot ESP32-S3 (OV3660): LIVE PREVIEW + DETECTION");

  if (!initCamera()) {
    Serial.println("Camera initialization failed!");
    while (true) delay(1000);
  }

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi connection failed! Check SSID/password and restart camera.");
    return;   // deteksi tetap jalan di loop()
  }

  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  server.on("/", HTTP_GET, handleRoot);
  server.on("/capture", HTTP_GET, handleCapture);
  server.begin();

  Serial.print("Open: http://");
  Serial.println(WiFi.localIP());
}

void loop() {
  server.handleClient();

  camera_fb_t* fb = esp_camera_fb_get();
  if (fb != nullptr) {
    processFlameDetection(fb);
    esp_camera_fb_return(fb);
  }
  delay(120);
}
