#pragma once
#include <BLEDevice.h>

// Background Bluetooth scan for the OBDLink dongle; sets obdlinkSeen when found.
static volatile bool obdlinkSeen = false;

class ObdScanCb : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) override {
    if (strstr(dev.getName().c_str(), "OBDLink")) obdlinkSeen = true;
  }
};

static void scanTask(void *) {
  BLEDevice::init("wrx-gauge");
  BLEScan *scan = BLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(new ObdScanCb());
  scan->setActiveScan(true);
  while (!obdlinkSeen) {
    scan->start(5, false);
    scan->clearResults();
    if (!obdlinkSeen) vTaskDelay(pdMS_TO_TICKS(15000));
  }
  vTaskDelete(nullptr);
}

static void startDetection() { xTaskCreatePinnedToCore(scanTask, "obdscan", 6144, nullptr, 1, nullptr, 0); }
