#pragma once
#include <Arduino.h>
#include "board.h"
#include "data_source.h"
#include "log.h"

// R1 ECU over K-line (L9637D on Serial1) plus a 0-25 V sensor for battery volts.
// Yamaha's protocol isn't public, so this probes the likely ones and logs raw replies.
namespace r1 {
static HardwareSerial &K = Serial1;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Metrics live;
static volatile uint32_t seq = 0;
static volatile bool forced = false;
static const float VSENSE_RATIO = 5.0f;  // 0-25 V module: 30k/7.5k divider

static float readVolts() {
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_VSENSE);
  return mv / 8 / 1000.0f * VSENSE_RATIO;
}

static void set(float Metrics::*field, float v) {
  portENTER_CRITICAL(&mux);
  live.*field = v;
  seq++;
  portEXIT_CRITICAL(&mux);
}

static Metrics unknown() {
  Metrics m;
  m.boostPsi = m.fbkc = m.flkc = m.iam = m.coolantC = m.afr = m.volts = m.rpm = m.iatC = NAN;
  m.gear = -1;
  m.valid = true;
  return m;
}

static String hex(const uint8_t *d, int n) {
  String s;
  char b[4];
  for (int i = 0; i < n; i++) { snprintf(b, sizeof b, "%02X ", d[i]); s += b; }
  return s;
}

// L9637D echoes every byte we send; drop the echo, then collect the reply.
static int xfer(const uint8_t *tx, int ntx, uint8_t *rx, int max, uint32_t waitMs) {
  while (K.available()) K.read();
  K.write(tx, ntx);
  K.flush();
  uint32_t t0 = millis();
  int echo = 0, n = 0;
  while (millis() - t0 < waitMs) {
    if (!K.available()) { vTaskDelay(1); continue; }
    uint8_t c = K.read();
    if (echo < ntx) { echo++; continue; }
    if (n < max) rx[n++] = c;
    t0 = millis() - waitMs + 20;  // stop 20 ms after the last byte
  }
  return n;
}

// ---- Yamaha dashboard protocol (~16064 baud): send 0x01, get a 5-byte frame ----
static bool tryDash() {
  K.begin(16064, SERIAL_8N1, PIN_K_RX, PIN_K_TX);
  uint8_t q = 0x01, r[16];
  for (int i = 0; i < 5; i++) {
    int n = xfer(&q, 1, r, sizeof r, 60);
    if (n) { LOG("dash 01 -> %s", hex(r, n).c_str()); return true; }
  }
  LOG("dash protocol: no reply");
  return false;
}

static void runDash() {
  uint8_t q = 0x01, r[16], last[16] = {};
  uint32_t ok = 0, fail = 0, lastLog = 0, lastSum = 0;
  for (int misses = 0; misses < 50;) {
    int n = xfer(&q, 1, r, sizeof r, 40);
    if (n) { ok++; misses = 0; } else { fail++; misses++; }
    // Log changed frames (max 5/s) so we can map bytes to RPM, gear, temp.
    if (n && memcmp(r, last, n) && millis() - lastLog > 200) {
      memcpy(last, r, n);
      lastLog = millis();
      LOG("dash %s", hex(r, n).c_str());
    }
    if (millis() - lastSum > 2000) {
      lastSum = millis();
      set(&Metrics::volts, readVolts());
    }
    if (millis() - lastSum < 50 && ok % 200 == 0) LOG("dash ok %lu fail %lu", ok, fail);
    vTaskDelay(pdMS_TO_TICKS(15));
  }
  LOG("dash: lost the ECU");
}

// ---- KWP2000 (ISO 14230) fast init at 10400 baud ----
static uint8_t cks(const uint8_t *d, int n) { uint8_t s = 0; while (n--) s += *d++; return s; }

static int kwp(uint8_t tgt, const uint8_t *data, int len, uint8_t *r, int max) {
  uint8_t f[16] = {(uint8_t)(0x80 | len), tgt, 0xF1};
  memcpy(f + 3, data, len);
  f[3 + len] = cks(f, 3 + len);
  return xfer(f, 4 + len, r, max, 150);
}

static uint8_t kwpTarget = 0;

static bool tryKwp() {
  static const uint8_t targets[] = {0x12, 0x11, 0x10, 0x33};
  uint8_t r[64];
  for (uint8_t tgt : targets) {
    // Wake-up: 0x00 at 360 baud holds the line low ~25 ms, then 25 ms idle.
    K.begin(360, SERIAL_8N1, PIN_K_RX, PIN_K_TX);
    K.write((uint8_t)0x00);
    K.flush();
    K.updateBaudRate(10400);
    vTaskDelay(pdMS_TO_TICKS(25));
    uint8_t start = 0x81;
    int n = kwp(tgt, &start, 1, r, sizeof r);
    if (n) LOG("kwp %02X start -> %s", tgt, hex(r, n).c_str());
    for (int i = 0; i + 3 < n; i++)
      if (r[i + 3] == 0xC1 || (r[i] & 0xC0) == 0x80 && r[i + 3] == 0xC1) { kwpTarget = tgt; return true; }
    vTaskDelay(pdMS_TO_TICKS(300));
  }
  LOG("kwp: no reply on 12/11/10/33");
  return false;
}

static void runKwp() {
  uint8_t r[64];
  // Survey: which local IDs answer to ReadDataByLocalIdentifier (0x21)?
  uint8_t good[32];
  int ngood = 0;
  for (int lid = 0x01; lid <= 0x40 && ngood < 32; lid++) {
    uint8_t q[2] = {0x21, (uint8_t)lid};
    int n = kwp(kwpTarget, q, 2, r, sizeof r);
    if (n > 4 && memchr(r, 0x61, n) && !memchr(r, 0x7F, n)) good[ngood++] = lid;
    if (n) LOG("kwp 21 %02X -> %s", lid, hex(r, n).c_str());
    vTaskDelay(pdMS_TO_TICKS(30));
  }
  LOG("kwp: %d local IDs answered", ngood);
  uint8_t idle[1] = {0x3E};  // TesterPresent keeps the session alive
  for (uint32_t i = 0, misses = 0; misses < 10; i++) {
    int n;
    if (ngood) {
      uint8_t q[2] = {0x21, good[i % ngood]};
      n = kwp(kwpTarget, q, 2, r, sizeof r);
      if (n && i % (ngood * 10) < ngood) LOG("kwp 21 %02X -> %s", good[i % ngood], hex(r, n).c_str());
    } else {
      n = kwp(kwpTarget, idle, 1, r, sizeof r);
    }
    misses = n ? 0 : misses + 1;
    if (i % 20 == 0) set(&Metrics::volts, readVolts());
    vTaskDelay(pdMS_TO_TICKS(60));
  }
  LOG("kwp: lost the ECU");
}

static void task(void *) {
  for (;;) {
    float v = readVolts();
    set(&Metrics::volts, v);
    LOG("R1 probe: battery %.1f V", v);
    if (tryDash()) runDash();
    else if (tryKwp()) runKwp();
    K.end();
    vTaskDelay(pdMS_TO_TICKS(5000));
  }
}
}  // namespace r1

class MiniSource : public DataSource {
 public:
  const char *name() const override { return "MINI"; }
  uint8_t cars() const override { return CAR_MINI; }
  // Mini mode when the voltage sensor sees a 12 V system (or the `mini` serial command).
  static bool detect() {
    if (r1::forced) return true;
    pinMode(PIN_VSENSE, INPUT_PULLDOWN);  // reads ~0 V when nothing is wired
    delay(2);
    float v = r1::readVolts();
    pinMode(PIN_VSENSE, INPUT);
    return v > 9.0f;
  }
  void begin() override {
    r1::live = r1::unknown();
    xTaskCreatePinnedToCore(r1::task, "r1", 6144, nullptr, 1, nullptr, 0);
  }
  bool poll(Metrics &m) override {
    if (r1::seq == seen_) return false;
    portENTER_CRITICAL(&r1::mux);
    m = r1::live;
    seen_ = r1::seq;
    portEXIT_CRITICAL(&r1::mux);
    return true;
  }
 private:
  uint32_t seen_ = 0;
};
