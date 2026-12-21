#pragma once
#include <BLEDevice.h>
#include <freertos/stream_buffer.h>
#include "data_source.h"
#include "detect.h"
#include "log.h"

// Talks to the OBDLink CX (ELM327/STN command set) over BLE in a background task.
namespace obd {
static BLERemoteCharacteristic *rx = nullptr, *tx = nullptr;
static StreamBufferHandle_t sb = nullptr;
static volatile bool connected = false;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Metrics live;
static volatile uint32_t seq = 0;

// Fill these in once we see the car's ROM ID in the log (RomRaider logger defs).
struct KnockAddrs { const char *romId; uint32_t fbkc, flkc, iam; };
static const KnockAddrs KNOCK_TABLE[] = {
    {"", 0, 0, 0},
};

static void set(float Metrics::*field, float v) {
  portENTER_CRITICAL(&mux);
  live.*field = v;
  seq++;
  portEXIT_CRITICAL(&mux);
}

static Metrics unknown() {
  Metrics m;
  m.boostPsi = m.fbkc = m.flkc = m.iam = m.coolantC = m.afr = m.volts = m.rpm = m.iatC = NAN;
  m.valid = true;
  return m;
}

static void onNotify(BLERemoteCharacteristic *, uint8_t *d, size_t n, bool) {
  xStreamBufferSend(sb, d, n, 0);
}

class ClientCb : public BLEClientCallbacks {
  void onConnect(BLEClient *) override {}
  void onDisconnect(BLEClient *) override { connected = false; }
};

// Send one command; return the reply up to the '>' prompt with line breaks as spaces.
static String cmd(const char *c, uint32_t timeoutMs = 1500) {
  xStreamBufferReset(sb);
  String s = String(c) + "\r";
  tx->writeValue((uint8_t *)s.c_str(), s.length(), !tx->canWriteNoResponse());
  String r;
  uint32_t t0 = millis();
  char ch;
  while (connected && millis() - t0 < timeoutMs) {
    if (xStreamBufferReceive(sb, &ch, 1, pdMS_TO_TICKS(20)) != 1) continue;
    if (ch == '>') { r.trim(); return r; }
    if (ch == '\r' || ch == '\n') { if (r.length() && !r.endsWith(" ")) r += ' '; }
    else r += ch;
  }
  r.trim();
  return r + " <timeout>";
}

// Hex bytes of a reply, with ISO-TP "0:"/"1:" line prefixes and the length line removed.
static int bytes(const String &r, uint8_t *out, int max) {
  int n = 0, i = 0;
  bool multi = r.indexOf(':') >= 0;
  while (i < (int)r.length() && n < max) {
    int j = r.indexOf(' ', i);
    if (j < 0) j = r.length();
    String tok = r.substring(i, j);
    i = j + 1;
    int colon = tok.indexOf(':');
    if (colon >= 0) tok = tok.substring(colon + 1);
    else if (multi && tok.length() == 3) continue;
    for (int k = 0; k + 1 < (int)tok.length() && n < max; k += 2) {
      if (!isxdigit(tok[k]) || !isxdigit(tok[k + 1])) return n;
      out[n++] = strtol(tok.substring(k, k + 2).c_str(), nullptr, 16);
    }
  }
  return n;
}

static uint32_t okCount = 0, failCount = 0;

// Mode 01 PID; returns data bytes after "41 pid", 0 on failure.
static int pid(uint8_t p, uint8_t *data, int max) {
  char c[8];
  snprintf(c, sizeof c, "01%02X", p);
  String r = cmd(c);
  uint8_t b[16];
  int n = bytes(r, b, sizeof b);
  if (n >= 3 && b[0] == 0x41 && b[1] == p) {
    okCount++;
    n = min(n - 2, max);
    memcpy(data, b + 2, n);
    return n;
  }
  if (failCount++ < 30) LOG("PID %02X failed: '%s'", p, r.c_str());
  return 0;
}

// SSM read of a 4-byte big-endian float at a RAM address (extended params).
static bool ssmFloat(uint32_t addr, float &out) {
  char c[40];
  snprintf(c, sizeof c, "A800%06lX%06lX%06lX%06lX", addr, addr + 1, addr + 2, addr + 3);
  String r = cmd(c);
  uint8_t b[8];
  if (bytes(r, b, sizeof b) < 5 || b[0] != 0xE8) {
    if (failCount++ < 30) LOG("SSM %06lX failed: '%s'", addr, r.c_str());
    return false;
  }
  uint32_t u = (uint32_t)b[1] << 24 | b[2] << 16 | b[3] << 8 | b[4];
  memcpy(&out, &u, 4);
  return true;
}

static bool findChars(BLEClient *c) {
  rx = tx = nullptr;
  auto *svcs = c->getServices();
  if (!svcs) return false;
  for (auto &sv : *svcs) {
    BLERemoteCharacteristic *n = nullptr, *w = nullptr;
    auto *chars = sv.second->getCharacteristics();
    for (auto &ch : *chars) {
      BLERemoteCharacteristic *k = ch.second;
      LOG("  svc %s chr %s%s%s", sv.second->getUUID().toString().c_str(), k->getUUID().toString().c_str(),
          k->canNotify() ? " notify" : "", (k->canWrite() || k->canWriteNoResponse()) ? " write" : "");
      if (!n && k->canNotify()) n = k;
      if (!w && (k->canWrite() || k->canWriteNoResponse())) w = k;
    }
    if (n && w && !rx) { rx = n; tx = w; }
  }
  if (rx) LOG("using rx %s tx %s", rx->getUUID().toString().c_str(), tx->getUUID().toString().c_str());
  return rx != nullptr;
}

static const KnockAddrs *knock = nullptr;

static bool init() {
  const char *setup[] = {"ATZ", "ATE0", "ATL0", "ATS0", "ATH0", "ATSP6", "ATSH7E0", "ATI", "STI", "ATRV"};
  for (const char *c : setup) {
    String r = cmd(c, 3000);
    LOG("%s -> '%s'", c, r.c_str());
    if (!connected) return false;
  }
  String r = cmd("0100", 5000);
  LOG("0100 -> '%s'", r.c_str());
  uint8_t b[16];
  if (bytes(r, b, sizeof b) < 2 || b[0] != 0x41) { LOG("ECU not answering (ignition on?)"); return false; }

  // SSM-over-CAN init: reply EA + 3-byte SSM ID + 5-byte ROM ID + capabilities.
  r = cmd("AA", 3000);
  LOG("SSM init -> '%s'", r.c_str());
  uint8_t s[64];
  int n = bytes(r, s, sizeof s);
  if (n >= 9 && s[0] == 0xEA) {
    char rom[11];
    snprintf(rom, sizeof rom, "%02X%02X%02X%02X%02X", s[4], s[5], s[6], s[7], s[8]);
    LOG("ROM ID %s", rom);
    for (auto &k : KNOCK_TABLE)
      if (!strcmp(k.romId, rom)) knock = &k;
    LOG(knock ? "knock addresses known" : "knock addresses unknown for this ROM: send me the log");
  }
  return true;
}

static void run() {
  uint8_t d[4];
  float baro = 101.3f;
  uint32_t lastSummary = millis();
  for (uint32_t i = 0; connected; i++) {
    // Boost every cycle; everything else takes turns.
    if (pid(0x0B, d, 1)) set(&Metrics::boostPsi, (d[0] - baro) * 0.145038f);
    float f;
    switch (i % 8) {
      case 0: if (pid(0x33, d, 1)) baro = d[0]; break;
      case 1: if (pid(0x05, d, 1)) set(&Metrics::coolantC, d[0] - 40); break;
      case 2: if (pid(0x34, d, 2) == 2) set(&Metrics::afr, (d[0] * 256 + d[1]) / 32768.0f * 14.7f); break;
      case 3: if (pid(0x42, d, 2) == 2) set(&Metrics::volts, (d[0] * 256 + d[1]) / 1000.0f); break;
      case 4: if (pid(0x0C, d, 2) == 2) set(&Metrics::rpm, (d[0] * 256 + d[1]) / 4.0f); break;
      case 5: if (pid(0x0F, d, 1)) set(&Metrics::iatC, d[0] - 40); break;
      case 6: if (knock && ssmFloat(knock->fbkc, f)) set(&Metrics::fbkc, f); break;
      case 7:
        if (knock && (i / 8) % 2 == 0 && ssmFloat(knock->flkc, f)) set(&Metrics::flkc, f);
        if (knock && (i / 8) % 2 == 1 && ssmFloat(knock->iam, f)) set(&Metrics::iam, f);
        break;
    }
    if (millis() - lastSummary > 10000) {
      lastSummary = millis();
      Metrics m;
      portENTER_CRITICAL(&mux); m = live; portEXIT_CRITICAL(&mux);
      LOG("ok %lu fail %lu | boost %.1f cool %.0f afr %.1f V %.1f rpm %.0f", okCount, failCount, m.boostPsi, m.coolantC, m.afr, m.volts, m.rpm);
    }
  }
}

static void task(void *) {
  while (!scanDone) vTaskDelay(pdMS_TO_TICKS(100));
  sb = xStreamBufferCreate(1024, 1);
  BLEClient *c = BLEDevice::createClient();
  c->setClientCallbacks(new ClientCb());
  for (;;) {
    LOG("connecting to %s", obdAddrStr);
    if (!c->connect(obdAddr, obdAddrType)) {
      LOG("connect failed");
      vTaskDelay(pdMS_TO_TICKS(5000));
      continue;
    }
    connected = true;
    LOG("connected, mtu %d", c->getMTU());
    if (!findChars(c)) {
      LOG("no notify+write characteristic pair found");
    } else {
      rx->registerForNotify(onNotify);
      if (init()) {
        LOG("polling");
        run();
      }
    }
    if (c->isConnected()) c->disconnect();
    connected = false;
    LOG("disconnected; retry in 3 s");
    portENTER_CRITICAL(&mux); live = unknown(); seq++; portEXIT_CRITICAL(&mux);
    vTaskDelay(pdMS_TO_TICKS(3000));
  }
}
}  // namespace obd

class SubaruSource : public DataSource {
 public:
  const char *name() const override { return "SUBARU"; }
  uint8_t cars() const override { return CAR_SUBARU; }
  void begin() override {
    obd::live = obd::unknown();
    xTaskCreatePinnedToCore(obd::task, "obd", 8192, nullptr, 1, nullptr, 0);
  }
  bool poll(Metrics &m) override {
    if (obd::seq == seen_) return false;
    portENTER_CRITICAL(&obd::mux);
    m = obd::live;
    seen_ = obd::seq;
    portEXIT_CRITICAL(&obd::mux);
    return true;
  }
 private:
  uint32_t seen_ = 0;
};
