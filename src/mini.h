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
  m.boostPsi = m.coolantC = m.afr = m.volts = m.rpm = m.iatC = m.wgdc = m.idc = NAN;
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

// Written by the serial task, read by the LVGL/USB task.
struct LineStats {
  uint32_t attempts, echoes, empty, partial, overflow, badFrames, received;
  uint32_t lastRxMs, baud;
  uint8_t target, sample[12], count;
  bool idleHigh, echo;
};
static LineStats stats;

static String diagnostics(bool verbose) {
  portENTER_CRITICAL(&mux);
  LineStats d = stats;
  portEXIT_CRITICAL(&mux);
  if (!d.attempts) return "K-line: no probes yet (requires MINI)";
  char buf[320];
  snprintf(buf, sizeof buf, "%s %lu   RX idle %s   Echo %s\nTX %lu   RX %lu   Empty %lu   Bad %lu",
           d.target ? "KWP" : "DASH", d.baud, d.idleHigh ? "HIGH" : "LOW",
           d.echo ? "yes" : "no", d.attempts, d.received, d.empty, d.badFrames);
  String result(buf);
  if (verbose) {
    snprintf(buf, sizeof buf, "\nTX GPIO%d RX GPIO%d  last request %02X  full echoes %lu  partial %lu  overflow %lu",
             PIN_K_TX, PIN_K_RX, d.target ? d.target : 1, d.echoes, d.partial, d.overflow);
    result += buf;
    if (d.count) {
      snprintf(buf, sizeof buf, "\nLast non-echo data %lu ms ago: ", millis() - d.lastRxMs);
      result += buf;
      result += hex(d.sample, d.count);
    } else result += "\nNo non-echo data received";
  }
  return result;
}

// Strip only a complete matching echo. Bound both stale input and continuous noise.
static int xfer(const uint8_t *tx, int ntx, uint8_t *rx, int max, uint32_t waitMs) {
  for (int i = 0; i < 256 && K.available(); ++i) K.read();
  bool high = digitalRead(PIN_K_RX);
  K.write(tx, ntx);
  K.flush();
  uint32_t start = millis(), last = start;
  uint8_t raw[80];  // largest response (64) plus largest request (16)
  int len = 0;
  while (millis() - start < waitMs + 40 && len < (int)sizeof raw) {
    bool prefix = len <= ntx && !memcmp(raw, tx, len);
    if (prefix ? millis() - start >= waitMs : millis() - last >= 20) break;
    int c = K.read();
    if (c < 0) { vTaskDelay(1); continue; }
    raw[len++] = c;
    last = millis();
  }
  bool echo = len >= ntx && !memcmp(raw, tx, ntx);
  bool partial = len && len < ntx && !memcmp(raw, tx, len);
  int offset = echo ? ntx : 0;
  int n = len - offset;
  bool overflow = n > max;
  if (!overflow) memcpy(rx, raw + offset, n);
  portENTER_CRITICAL(&mux);
  stats.attempts++;
  stats.idleHigh = high;
  stats.baud = ntx == 1 ? 16064 : 10400;
  stats.target = ntx == 1 ? 0 : tx[1];
  stats.echo = echo;
  stats.echoes += echo;
  stats.partial += partial;
  stats.overflow += overflow;
  stats.empty += !n;
  if (n) {
    stats.received++;
    stats.lastRxMs = last;
    stats.count = n > 12 ? 12 : n;
    memcpy(stats.sample, raw + offset, stats.count);
  }
  stats.badFrames += overflow || (ntx == 1 && n && n != 5);
  portEXIT_CRITICAL(&mux);
  return overflow ? 0 : n;
}

// ---- Yamaha dashboard protocol (~16064 baud): send 0x01, get a 5-byte frame ----
static bool tryDash() {
  K.begin(16064, SERIAL_8N1, PIN_K_RX, PIN_K_TX);
  uint8_t q = 0x01, r[16];
  for (int i = 0; i < 5; i++) {
    int n = xfer(&q, 1, r, sizeof r, 60);
    if (n) LOG("dash 01 -> %s", hex(r, n).c_str());
    if (n == 5) return true;
  }
  LOG("dash: no 5-byte frame");
  return false;
}

static void runDash() {
  uint8_t q = 0x01, r[16], last[16] = {};
  uint32_t ok = 0, fail = 0, lastLog = 0, lastSum = 0;
  for (int misses = 0; misses < 50;) {
    int n = xfer(&q, 1, r, sizeof r, 40);
    if (n != 5) n = 0;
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
  int n = xfer(f, 4 + len, r, max, 150);
  if (!n) return 0;
  // Only accept addressed short frames supported by this decoder.
  if (n < 5 || !(r[0] & 0x80) || (r[0] & 63) != n - 4 ||
      r[1] != 0xF1 || (tgt != 0x33 && r[2] != tgt) || cks(r, n - 1) != r[n - 1]) {
    portENTER_CRITICAL(&mux);
    stats.badFrames++;
    portEXIT_CRITICAL(&mux);
    return 0;
  }
  return n;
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
    if (n && r[3] == 0xC1) { kwpTarget = r[2]; return true; }
    vTaskDelay(pdMS_TO_TICKS(300));
  }
  LOG("kwp: no valid start on 12/11/10/33");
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
    if (n >= 6 && r[3] == 0x61 && r[4] == lid) good[ngood++] = lid;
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
    LOG("R1 GPIO16 scaled %.1f V (needs divider)", v);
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
