#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Adafruit_NeoPixel.h>
#include <math.h>
#include "driver/i2s_std.h"

// Wi-Fi e servidor Flask na porta 8000
static const char *WIFI_SSID = "NOME_WIFI";
static const char *WIFI_PASSWORD = "SENHA_WIFI";
static const char *SERVER_URL = "http://IP_SERVIDOR:8000/process_voice";

// Pinos do microfone INMP441
#define I2S_SCK 4
#define I2S_WS  5
#define I2S_SD  6

// LED RGB integrado no ESP32-S3
#define RGB_LED_PIN 48
#define NUM_PIXELS  1

// Audio validado: 16 kHz, 16-bit, mono, I2S_STD_SLOT_LEFT, >> 14
static const uint32_t SAMPLE_RATE = 16000;
static const float WAKE_SECONDS = 1.6f;
static const float COMMAND_SECONDS = 2.4f;
static const size_t WAKE_SAMPLES = (size_t)(SAMPLE_RATE * WAKE_SECONDS);
static const size_t COMMAND_SAMPLES = (size_t)(SAMPLE_RATE * COMMAND_SECONDS);
static const size_t CHUNK_SAMPLES = 256;

static const float AUDIO_GAIN = 1.0f;
static const float TRIGGER_RMS = 2000.0f;

Adafruit_NeoPixel ledRgb(NUM_PIXELS, RGB_LED_PIN, NEO_GRB + NEO_KHZ800);
i2s_chan_handle_t rx_handle = NULL;

static int16_t *wake_buffer = NULL;
static int16_t *cmd_buffer = NULL;
static int32_t i2s_read_buf[CHUNK_SAMPLES];

// Estado persistente da cor do comando (só muda ao receber novo comando)
static uint8_t active_r = 0;
static uint8_t active_g = 0;
static uint8_t active_b = 0;

static void applyActiveLed() {
  ledRgb.setPixelColor(0, ledRgb.Color(active_r, active_g, active_b));
  ledRgb.show();
}

static float calculateRms(const int16_t *buf, size_t count) {
  if (count == 0) return 0.0f;
  double sum_sq = 0.0;
  for (size_t i = 0; i < count; i++) {
    double s = (double)buf[i];
    sum_sq += s * s;
  }
  return (float)sqrt(sum_sq / (double)count);
}

static bool initMicrophoneI2S() {
  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  if (i2s_new_channel(&chan_cfg, NULL, &rx_handle) != ESP_OK) {
    return false;
  }

  i2s_std_config_t std_cfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
      I2S_DATA_BIT_WIDTH_32BIT,
      I2S_SLOT_MODE_MONO
    ),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)I2S_SCK,
      .ws = (gpio_num_t)I2S_WS,
      .dout = I2S_GPIO_UNUSED,
      .din = (gpio_num_t)I2S_SD,
      .invert_flags = {
        .mclk_inv = false,
        .bclk_inv = false,
        .ws_inv = false
      }
    }
  };
  std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;

  if (i2s_channel_init_std_mode(rx_handle, &std_cfg) != ESP_OK ||
      i2s_channel_enable(rx_handle) != ESP_OK) {
    return false;
  }

  return true;
}

static size_t readAudioChunk(int16_t *dest, size_t max_samples) {
  size_t bytes_to_read = max_samples * sizeof(int32_t);
  size_t bytes_read = 0;

  esp_err_t res = i2s_channel_read(rx_handle, i2s_read_buf, bytes_to_read, &bytes_read, 1000);
  if (res != ESP_OK || bytes_read == 0) {
    return 0;
  }

  size_t samples_read = bytes_read / sizeof(int32_t);
  for (size_t i = 0; i < samples_read; i++) {
    int32_t shifted = i2s_read_buf[i] >> 14;
    float scaled = (float)shifted * AUDIO_GAIN;
    if (scaled > 32767.0f) scaled = 32767.0f;
    if (scaled < -32768.0f) scaled = -32768.0f;
    dest[i] = (int16_t)scaled;
  }

  return samples_read;
}

static size_t captureWindow(int16_t *dest, size_t target_samples, const int16_t *initial_chunk, size_t initial_count) {
  size_t captured = 0;
  if (initial_chunk != NULL && initial_count > 0) {
    size_t copy_n = (initial_count > target_samples) ? target_samples : initial_count;
    memcpy(dest, initial_chunk, copy_n * sizeof(int16_t));
    captured = copy_n;
  }

  while (captured < target_samples) {
    size_t remaining = target_samples - captured;
    size_t to_read = (remaining > CHUNK_SAMPLES) ? CHUNK_SAMPLES : remaining;
    size_t got = readAudioChunk(&dest[captured], to_read);
    if (got == 0) break;
    captured += got;
  }

  return captured;
}

static String sendAudioStage(const char *stage, const int16_t *samples, size_t sample_count) {
  if (WiFi.status() != WL_CONNECTED || sample_count == 0) {
    return "";
  }

  HTTPClient http;
  http.begin(SERVER_URL);
  http.addHeader("Content-Type", "application/octet-stream");
  http.addHeader("X-Stage", stage);
  http.setTimeout(8000);

  size_t byte_count = sample_count * sizeof(int16_t);
  int http_code = http.POST((uint8_t *)samples, byte_count);
  String response = "";
  if (http_code == 200) {
    response = http.getString();
    response.trim();
  }
  http.end();
  return response;
}

static void applyLedCommand(const String &cmd) {
  if (cmd == "VERMELHA") {
    active_r = 255; active_g = 0;   active_b = 0;
    applyActiveLed();
  } else if (cmd == "VERDE") {
    active_r = 0;   active_g = 255; active_b = 0;
    applyActiveLed();
  } else if (cmd == "AZUL") {
    active_r = 0;   active_g = 0;   active_b = 255;
    applyActiveLed();
  } else if (cmd == "DESLIGAR") {
    active_r = 0;   active_g = 0;   active_b = 0;
    applyActiveLed();
  }
}

static void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(250);
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  ledRgb.begin();
  ledRgb.setBrightness(60);
  applyActiveLed();

  wake_buffer = (int16_t *)malloc(WAKE_SAMPLES * sizeof(int16_t));
  cmd_buffer = (int16_t *)malloc(COMMAND_SAMPLES * sizeof(int16_t));

  if (wake_buffer == NULL || cmd_buffer == NULL || !initMicrophoneI2S()) {
    while (true) {
      delay(1000);
    }
  }

  connectWiFi();
  applyActiveLed();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  int16_t first_chunk[CHUNK_SAMPLES];
  size_t count = readAudioChunk(first_chunk, CHUNK_SAMPLES);
  if (count == 0) {
    delay(10);
    return;
  }

  float rms = calculateRms(first_chunk, count);
  if (rms >= TRIGGER_RMS) {
    size_t wake_captured = captureWindow(wake_buffer, WAKE_SAMPLES, first_chunk, count);
    String wake_result = sendAudioStage("wake", wake_buffer, wake_captured);

    if (wake_result == "WAKE_OK") {
      size_t cmd_captured = captureWindow(cmd_buffer, COMMAND_SAMPLES, NULL, 0);
      String cmd_result = sendAudioStage("command", cmd_buffer, cmd_captured);
      applyLedCommand(cmd_result);
    }
  }

  delay(10);
}
