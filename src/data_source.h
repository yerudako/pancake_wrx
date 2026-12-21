#pragma once
#include <Arduino.h>

struct Metrics {
  float boostPsi = 0;      // MAP - baro
  float fbkc = 0;          // feedback knock correction, degrees
  float flkc = 0;          // fine learned knock correction, degrees
  float iam = 1.0;         // ignition advance multiplier, 0..1
  float coolantC = 0;
  float afr = 14.7;
  float volts = 0;
  bool valid = false;
};

class DataSource {
 public:
  virtual ~DataSource() = default;
  virtual void begin() {}
  virtual const char *name() const = 0;
  virtual bool poll(Metrics &m) = 0;  // true when m was updated
};

class SimSource : public DataSource {
 public:
  const char *name() const override { return "SIM"; }
  bool poll(Metrics &m) override {
    uint32_t now = millis();
    if (now - last_ < 50) return false;
    last_ = now;
    float t = now / 1000.0f;
    // Throttle cycle: cruise, pull to ~18 psi, lift.
    float phase = fmodf(t, 12.0f);
    float target = phase < 6 ? -8.0f : (phase < 9 ? (phase - 6) * 6.5f : -12.0f);
    m.boostPsi += (target - m.boostPsi) * 0.08f;
    m.fbkc = (m.boostPsi > 15 && (now / 700) % 5 == 0) ? -1.4f : 0.0f;
    m.flkc = -0.35f;
    m.iam = 1.0f;
    m.coolantC = min(92.0f, 20.0f + t * 2.0f) + sinf(t / 7) * 1.5f;
    m.afr = m.boostPsi > 2 ? 11.2f + random(-2, 3) * 0.05f : 14.7f + sinf(t * 3) * 0.3f;
    m.volts = 14.1f + sinf(t / 3) * 0.15f;
    m.valid = true;
    return true;
  }
 private:
  uint32_t last_ = 0;
};
