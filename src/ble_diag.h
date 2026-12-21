#pragma once
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <atomic>
#include "log.h"
#include "drivelog.h"

// Read-only NUS diagnostics. All filesystem and command work runs in loop(),
// never in a BLE callback. One bounded packet per tick, default ATT MTU safe.
namespace diag {
static const char *SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
static BLEServer *server = nullptr;
static BLECharacteristic *tx = nullptr;
static BLE2902 *cccd = nullptr;
static std::atomic<bool> connected{false};
static std::atomic<bool> resetSession{false};
static std::atomic<uint32_t> deadline{0};
static QueueHandle_t commands = nullptr;
struct Command { char text[32]; };
static bool advertising = false, live = false;
static uint32_t lastSend = 0, seen = 0;
static String pending;
static size_t offset = 0;
static File file;
static size_t remaining = 0;
static int kind = 0, index = 0, endIndex = 0;
static bool active() {
  uint32_t until = deadline.load();
  return until && (int32_t)(until - millis()) > 0;
}
class ServerCb : public BLEServerCallbacks {
  void onConnect(BLEServer *) override { connected = true; resetSession = true; }
  void onDisconnect(BLEServer *) override { connected = false; resetSession = true; }
};
class RxCb : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    if (!active() || !connected || !commands) return;
    auto value = c->getValue();
    if (!value.length() || value.length() >= sizeof(Command::text)) return;
    Command cmd{};
    memcpy(cmd.text, value.c_str(), value.length());
    xQueueSend(commands, &cmd, 0);
  }
};
static void cancel() {
  if (file) file.close();
  kind = 0; remaining = 0; pending = ""; offset = 0; live = false;
}
static void begin() {
  BLEDevice::init("Pancake");
  commands = xQueueCreate(8, sizeof(Command));
  server = BLEDevice::createServer();
  server->setCallbacks(new ServerCb());
  BLEService *svc = server->createService(SERVICE);
  tx = svc->createCharacteristic("6e400003-b5a3-f393-e0a9-e50e24dcca9e", BLECharacteristic::PROPERTY_NOTIFY);
  cccd = new BLE2902();
  tx->addDescriptor(cccd);
  auto *rx = svc->createCharacteristic("6e400002-b5a3-f393-e0a9-e50e24dcca9e",
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  rx->setCallbacks(new RxCb());
  svc->start();
  BLEDevice::getAdvertising()->addServiceUUID(SERVICE);
  BLEDevice::getAdvertising()->setScanResponse(true);
}
static void enable() {
  deadline = millis() + 300000;
  LOG("BLE diagnostics enabled for 5 minutes");
}
static void queueText(const String &s) { pending = s; offset = 0; }
static void command(const char *raw, const char *mode) {
  String cmd(raw); cmd.trim(); cmd.toLowerCase();
  if (cmd == "stop") { cancel(); queueText("OK stopped\n"); return; }
  if (kind || offset < pending.length()) return;
  if (cmd == "tail") queueText(dlog::tail());
  else if (cmd == "live") { live = true; seen = dlog::version; queueText("OK live\n"); }
  else if (cmd == "status") {
    queueText(String("mode=") + mode + " uptime_ms=" + millis() + " heap=" + ESP.getFreeHeap() + "\n");
  } else if (cmd == "log") {
    live = false; kind = 1; index = 0; endIndex = 1; queueText("--- LOG BEGIN ---\n");
  } else if (cmd == "drive") {
    live = false; drive::flush(); drive::range(index, endIndex);
    kind = 2; queueText(String("--- DRIVE BEGIN ---\n") + drive::HEADER + "\n");
  } else queueText("Commands: log tail live stop drive status\n");
}
static void tick(const char *mode) {
  if (!server || !commands) return;
  if (resetSession.exchange(false)) {
    cancel(); xQueueReset(commands); advertising = false;
  }
  if (!active()) {
    if (advertising) { BLEDevice::getAdvertising()->stop(); advertising = false; }
    if (connected) server->disconnect(server->getConnId());
    cancel(); return;
  }
  if (!connected) {
    if (!advertising) { BLEDevice::startAdvertising(); advertising = true; }
    return;
  }
  if (!cccd->getNotifications()) return;
  Command cmd;
  if (xQueueReceive(commands, &cmd, 0) == pdTRUE) command(cmd.text, mode);
  if (millis() - lastSend < 30) return;
  lastSend = millis();
  if (offset >= pending.length()) {
    pending = ""; offset = 0;
    if (kind) {
      if (!file && index >= 0 && index <= endIndex) {
        // Protect debug file open against concurrent rotation; never hold
        // the logger mutex while sending over BLE.
        if (kind == 1) xSemaphoreTake(dlog::mtx, portMAX_DELAY);
        file = LittleFS.open(kind == 1 ? (index == 0 ? dlog::OLD : dlog::PATH) : drive::path(index).c_str(), "r");
        if (file && kind == 2) file.readStringUntil('\n');
        remaining = file ? file.size() - file.position() : 0;
        if (kind == 1) xSemaphoreGive(dlog::mtx);
        index++;
      }
      if (file && remaining) {
        char buf[21];
        if (kind == 1) xSemaphoreTake(dlog::mtx, portMAX_DELAY);
        size_t n = file.read((uint8_t *)buf, min(remaining, (size_t)20));
        if (kind == 1) xSemaphoreGive(dlog::mtx);
        remaining -= n;
        if (!n) { cancel(); queueText("--- EXPORT ERROR ---\n"); }
        else { buf[n] = 0; queueText(buf); }
      } else if (file) file.close();
      else if (index < 0 || index > endIndex) {
        queueText(kind == 1 ? "--- LOG END ---\n" : "--- DRIVE END ---\n"); kind = 0;
      }
    } else if (live && seen != dlog::version) {
      // Best effort rolling tail; overlapping lines are intentional.
      seen = dlog::version; queueText(dlog::tail());
    }
  }
  if (offset < pending.length()) {
    size_t n = min((size_t)20, pending.length() - offset);
    tx->setValue((uint8_t *)pending.c_str() + offset, n);
    tx->notify();
    offset += n;
  }
}
} // namespace diag
