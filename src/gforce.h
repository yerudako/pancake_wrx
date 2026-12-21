#pragma once
// G-force from the on-board QMI8658. Works in any mounting: "down" is learned from gravity,
// forward/back is the screen's facing direction, side-to-side is the rest.
#include <Wire.h>
#include <Preferences.h>
#include <SensorQMI8658.hpp>
#include "board.h"
#include "log.h"

namespace gforce {
inline SensorQMI8658 qmi;
inline bool ok = false;
inline float rest[3] = {0, 0, 1};        // gravity, slowly tracked
inline float fwd[3], side[3];            // unit axes in sensor coordinates
inline float lat = 0, lon = 0, peak = 0;  // smoothed g
inline bool haveRest = false;
inline bool calibrated = false;          // saved by long-press; stops auto-levelling

inline float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// Forward = screen normal (z) with gravity removed; flat on a desk falls back to y.
inline void axes() {
  float n = sqrtf(dot(rest, rest));
  if (n < 0.1f) return;
  float d[3] = {rest[0] / n, rest[1] / n, rest[2] / n};
  float f[3] = {0, 0, 1};
  if (fabsf(d[2]) > 0.8f) { f[1] = -1; f[2] = 0; }
  float k = dot(f, d);
  for (int i = 0; i < 3; i++) f[i] -= k * d[i];
  float m = sqrtf(dot(f, f));
  for (int i = 0; i < 3; i++) fwd[i] = f[i] / m;
  side[0] = d[1] * fwd[2] - d[2] * fwd[1];
  side[1] = d[2] * fwd[0] - d[0] * fwd[2];
  side[2] = d[0] * fwd[1] - d[1] * fwd[0];
}

inline void begin() {
  ok = qmi.begin(Wire, QMI8658_L_SLAVE_ADDRESS, PIN_I2C_SDA, PIN_I2C_SCL) ||
       qmi.begin(Wire, QMI8658_H_SLAVE_ADDRESS, PIN_I2C_SDA, PIN_I2C_SCL);
  if (ok) {
    qmi.configAccelerometer(SensorQMI8658::ACC_RANGE_4G, SensorQMI8658::ACC_ODR_250Hz, SensorQMI8658::LPF_MODE_0);
    qmi.enableAccelerometer();
  }
  Preferences p;
  p.begin("g", true);
  if (p.getBytes("rest", rest, sizeof rest) == sizeof rest) { calibrated = haveRest = true; axes(); }
  p.end();
  LOG("imu: %s%s", ok ? "ok" : "not found", calibrated ? " (calibrated)" : "");
}

inline bool read(float *a) { return ok && qmi.getAccelerometer(a[0], a[1], a[2]); }

inline void level() {
  float a[3];
  if (read(a)) { memcpy(rest, a, sizeof a); haveRest = true; axes(); }
}

// Calibrate: average 0.5 s at rest in the mounted position and save it for every boot.
inline void calibrate() {
  float sum[3] = {0, 0, 0}, a[3];
  int n = 0;
  for (int i = 0; i < 25; i++, delay(20))
    if (read(a)) { for (int j = 0; j < 3; j++) sum[j] += a[j]; n++; }
  if (n) {
    for (int j = 0; j < 3; j++) rest[j] = sum[j] / n;
    haveRest = calibrated = true;
    axes();
    Preferences p;
    p.begin("g", false);
    p.putBytes("rest", rest, sizeof rest);
    p.end();
    LOG("imu: calibrated %.2f %.2f %.2f", rest[0], rest[1], rest[2]);
  }
  lat = lon = peak = 0;
}

// Call every 20 ms. Until calibrated, gravity is re-learned over ~20 s.
inline void poll() {
  float a[3];
  if (!read(a)) return;
  if (!haveRest) { level(); return; }
  if (!calibrated) {
    for (int i = 0; i < 3; i++) rest[i] += 0.001f * (a[i] - rest[i]);
    axes();
  }
  float d[3] = {a[0] - rest[0], a[1] - rest[1], a[2] - rest[2]};
  lat += 0.2f * (dot(d, side) - lat);
  lon += 0.2f * (dot(d, fwd) - lon);
  peak = max(peak, sqrtf(lat * lat + lon * lon));
}
}  // namespace gforce
