#pragma once
// Beeps through the on-board ES8311 codec and the speaker on the MX1.25 socket.
#include <ESP_I2S.h>
#include "es8311.h"
#include "log.h"

namespace sound {
constexpr int RATE = 16000, PIN_PA = 46;
inline I2SClass i2s;
inline bool ok = false;

inline void begin() {
  pinMode(PIN_PA, OUTPUT);
  digitalWrite(PIN_PA, LOW);
  i2s.setPins(9, 45, 8, 10, 42);  // BCLK, WS, DOUT, DIN, MCLK
  if (!i2s.begin(I2S_MODE_STD, RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) { dlog::logf("sound: i2s fail"); return; }
  es8311_handle_t es = es8311_create(0, ES8311_ADDRRES_0);
  const es8311_clock_config_t clk = {false, false, true, RATE * 256, RATE};
  ok = es && es8311_init(es, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) == ESP_OK &&
       es8311_voice_volume_set(es, 80, nullptr) == ESP_OK;
  dlog::logf(ok ? "sound: ok" : "sound: es8311 fail");
}

inline void beepTask(void *arg) {
  uint32_t a = (uint32_t)arg;
  int hz = a & 0xFFFF, ms = a >> 16, n = RATE * ms / 1000;
  static int16_t buf[256 * 2];
  digitalWrite(PIN_PA, HIGH);
  delay(5);
  for (int i = 0; i < n;) {
    int k = min(256, n - i);
    for (int j = 0; j < k; j++, i++) {
      int16_t v = ((i * 2 * hz / RATE) & 1) ? 6000 : -6000;
      buf[2 * j] = buf[2 * j + 1] = v;
    }
    i2s.write((uint8_t *)buf, k * 4);
  }
  memset(buf, 0, sizeof(buf));
  i2s.write((uint8_t *)buf, sizeof(buf));
  digitalWrite(PIN_PA, LOW);
  vTaskDelete(nullptr);
}

inline void beep(int hz = 2000, int ms = 120) {
  if (ok) xTaskCreate(beepTask, "beep", 3072, (void *)(uint32_t)((ms << 16) | hz), 1, nullptr);
}
}  // namespace sound
