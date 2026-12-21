#pragma once
#include <Arduino.h>

struct Metrics {
  float boostPsi = 0;      // MAP - baro
  float coolantC = 0;
  float afr = 14.7;
  float volts = 0;
  float rpm = 0;
  float iatC = 0;
  float wgdc = 0;           // wastegate duty, %
  float idc = 0;            // injector duty, %
  int gear = 0;            // 0 = neutral, -1 = unknown
  bool valid = false;
};

// Which pages a source has data for.
enum CarMask : uint8_t { CAR_SUBARU = 1, CAR_MINI = 2, CAR_ALL = 3 };

class DataSource {
 public:
  virtual ~DataSource() = default;
  virtual void begin() {}
  virtual const char *name() const = 0;
  virtual uint8_t cars() const = 0;
  virtual bool poll(Metrics &m) = 0;  // true when m was updated
};

class SimSource : public DataSource {
 public:
  const char *name() const override { return "SIM"; }
  uint8_t cars() const override { return CAR_ALL; }
  bool poll(Metrics &m) override {
    uint32_t now = millis();
    if (now - last_ < 50) return false;
    last_ = now;
    float t = now / 1000.0f;
    // Throttle cycle: cruise, pull to ~18 psi, lift; every 3rd pull overboosts and runs lean.
    float phase = fmodf(t, 12.0f);
    bool bad = (int)(t / 12) % 3 == 2;
    float target = phase < 6 ? -8.0f : (phase < 9 ? (phase - 6) * (bad ? 7.5f : 6.0f) : -12.0f);
    m.boostPsi += (target - m.boostPsi) * 0.08f;
    m.coolantC = min(92.0f, 20.0f + t * 1.0f) + sinf(t / 7) * 1.5f;
    m.afr = m.boostPsi > 2 ? (bad ? 12.8f : 11.2f) + random(-2, 3) * 0.05f : 14.7f + sinf(t * 3) * 0.3f;
    m.volts = 14.1f + sinf(t / 3) * 0.15f;
    // R1 revs through the gears roughly in step with the boost cycle.
    float rev = phase < 6 ? 0.25f : (phase < 9 ? (phase - 6) / 3 : 0.1f);
    m.rpm += (1300 + rev * 12500 - m.rpm) * 0.08f;
    m.gear = phase < 6 ? 3 : (phase < 9 ? 2 : 4);
    m.iatC = 28 + sinf(t / 9) * 3;
    m.wgdc = m.boostPsi > 0 ? (bad ? 98.0f : 70.0f + m.boostPsi) : 0.0f;
    m.idc = m.boostPsi > 2 ? (bad ? 92.0f : 75.0f) : 6.0f + m.rpm / 1000;
    m.valid = true;
    return true;
  }
 private:
  uint32_t last_ = 0;
};
