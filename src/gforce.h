#pragma once
// G-force from the on-board QMI8658. Screen faces the driver: x = side, z = forward/back.
#include <Wire.h>
#include <SensorQMI8658.hpp>
#include "board.h"
#include "log.h"

namespace gforce {
inline SensorQMI8658 qmi;
inline bool ok = false;
inline float zx = 0, zz = 0;           // resting offset (car parked)
inline float lat = 0, lon = 0, peak = 0;  // smoothed g

inline void begin() {
  ok = qmi.begin(Wire, QMI8658_L_SLAVE_ADDRESS, PIN_I2C_SDA, PIN_I2C_SCL) ||
       qmi.begin(Wire, QMI8658_H_SLAVE_ADDRESS, PIN_I2C_SDA, PIN_I2C_SCL);
  if (ok) {
    qmi.configAccelerometer(SensorQMI8658::ACC_RANGE_4G, SensorQMI8658::ACC_ODR_250Hz, SensorQMI8658::LPF_MODE_0);
    qmi.enableAccelerometer();
  }
  LOG("imu: %s", ok ? "ok" : "not found");
}

inline bool read(float &x, float &z) {
  float y;
  return ok && qmi.getAccelerometer(x, y, z);
}

// Call while parked: current reading becomes zero, peak resets.
inline void zero() {
  float x, z;
  if (read(x, z)) { zx = x; zz = z; }
  lat = lon = peak = 0;
}

inline void poll() {
  float x, z;
  if (!read(x, z)) return;
  lat += 0.2f * ((x - zx) - lat);
  lon += 0.2f * ((z - zz) - lon);
  peak = max(peak, sqrtf(lat * lat + lon * lon));
}
}  // namespace gforce
