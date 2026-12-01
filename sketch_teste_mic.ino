#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <math.h>
#include "driver/i2s_std.h"

// Pinos do microfone INMP441
#define I2S_SCK 4
#define I2S_WS  5
#define I2S_SD  6

// LED RGB integrado no ESP32-S3
#define RGB_LED_PIN 48
#define NUM_PIXELS  1

// 16 kHz, 16-bit, mono por 2.2s
static const uint32_t SAMPLE_RATE = 16000;
static const float RECORD_SECONDS = 2.2f;
static const size_t TOTAL_SAMPLES = (size_t)(SAMPLE_RATE * RECORD_SECONDS);
static const size_t CHUNK_SAMPLES = 256;

static const float AUDIO_GAIN = 1.0f;
static const float TRIGGER_RMS = 2000.0f;

Adafruit_NeoPixel ledRgb(NUM_PIXELS, RGB_LED_PIN, NEO_GRB + NEO_KHZ800);
i2s_chan_handle_t rx_handle = NULL;

static int16_t *audio_buffer = NULL;
static int32_t i2s_read_buf[CHUNK_SAMPLES];

static void setLedColor(uint8_t r, uint8_t g, uint8_t b) {
  ledRgb.setPixelColor(0, ledRgb.Color(r, g, b));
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

static void sendPcmOverSerial(const int16_t *samples, size_t sampleCount) {
  uint32_t byteCount = (uint32_t)(sampleCount * sizeof(int16_t));
  const uint8_t magicStart[4] = {'A', 'U', 'D', '0'};
  const uint8_t magicEnd[4]   = {'E', 'N', 'D', '0'};

  Serial.write(magicStart, 4);
  Serial.write((const uint8_t *)&byteCount, sizeof(uint32_t));
  Serial.write((const uint8_t *)samples, byteCount);
  Serial.write(magicEnd, 4);
  Serial.flush();
}

void setup() {
  Serial.begin(921600);
  delay(800);

  ledRgb.begin();
  ledRgb.setBrightness(40);
  setLedColor(0, 20, 0);

  audio_buffer = (int16_t *)malloc(TOTAL_SAMPLES * sizeof(int16_t));
  if (audio_buffer == NULL || !initMicrophoneI2S()) {
    setLedColor(80, 0, 0);
    while (true) {
      delay(1000);
    }
  }
}

void loop() {
  size_t count = readAudioChunk(audio_buffer, CHUNK_SAMPLES);
  if (count == 0) {
    delay(10);
    return;
  }

  float rms = calculateRms(audio_buffer, count);
  if (rms >= TRIGGER_RMS) {
    setLedColor(80, 80, 0);
    size_t captured = count;
    while (captured < TOTAL_SAMPLES) {
      size_t remaining = TOTAL_SAMPLES - captured;
      size_t toRead = (remaining > CHUNK_SAMPLES) ? CHUNK_SAMPLES : remaining;
      size_t got = readAudioChunk(&audio_buffer[captured], toRead);
      if (got == 0) break;
      captured += got;
    }

    setLedColor(0, 0, 80);
    sendPcmOverSerial(audio_buffer, captured);
    delay(400);
    setLedColor(0, 20, 0);
  }

  delay(10);
}
