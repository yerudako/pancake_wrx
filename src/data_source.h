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
  float rpm = 0;
  float iatC = 0;
  int gear = 0;            // 0 = neutral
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

// Placeholder until the OBDLink CX arrives: connects nothing yet.
class SubaruSource : public DataSource {
 public:
  const char *name() const override { return "SUBARU"; }
  uint8_t cars() const override { return CAR_SUBARU; }
  bool poll(Metrics &) override { return false; }
};

// Placeholder until the K-line interface for the R1 ECU is wired.
class MiniSource : public DataSource {
 public:
  const char *name() const override { return "MINI"; }
  uint8_t cars() const override { return CAR_MINI; }
  static bool detect() { return false; }
  bool poll(Metrics &) override { return false; }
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
    // R1 revs through the gears roughly in step with the boost cycle.
    float rev = phase < 6 ? 0.25f : (phase < 9 ? (phase - 6) / 3 : 0.1f);
    m.rpm += (1300 + rev * 12500 - m.rpm) * 0.08f;
    m.gear = phase < 6 ? 3 : (phase < 9 ? 2 : 4);
    m.iatC = 28 + sinf(t / 9) * 3;
    m.valid = true;
    return true;
  }
 private:
  uint32_t last_ = 0;
};
