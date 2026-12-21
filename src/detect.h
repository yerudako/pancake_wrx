#pragma once
#include <BLEDevice.h>
#include "log.h"

// Background Bluetooth scan for the OBDLink dongle; sets obdlinkSeen when found.
static volatile bool obdlinkSeen = false, scanDone = false;
static BLEAddress obdAddr;
static uint8_t obdAddrType = 0;
static char obdAddrStr[24] = "";
static int scanSeen = 0;

class ObdScanCb : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) override {
    scanSeen++;
    if (obdlinkSeen || !strstr(dev.getName().c_str(), "OBDLink")) return;
    obdAddr = dev.getAddress();
    obdAddrType = dev.getAddressType();
    snprintf(obdAddrStr, sizeof obdAddrStr, "%s", dev.getAddress().toString().c_str());
    obdlinkSeen = true;
  }
};

static void scanTask(void *) {
  BLEDevice::init("wrx-gauge");
  BLEScan *scan = BLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(new ObdScanCb());
  scan->setActiveScan(true);
  while (!obdlinkSeen) {
    scanSeen = 0;
    scan->start(5, false);
    scan->clearResults();
    if (obdlinkSeen) LOG("found OBDLink at %s", obdAddrStr);
    else LOG("BLE scan: no OBDLink (%d adverts)", scanSeen);
    if (!obdlinkSeen) vTaskDelay(pdMS_TO_TICKS(15000));
  }
  scanDone = true;
  vTaskDelete(nullptr);
}

static void startDetection() { xTaskCreatePinnedToCore(scanTask, "obdscan", 6144, nullptr, 1, nullptr, 0); }
