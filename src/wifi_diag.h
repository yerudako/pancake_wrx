#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <atomic>
#include <limits.h>
#include "log.h"
#include "drivelog.h"

// HTTP runs in its own low-priority task. Only debug files are exported;
// no remote commands, deletion, or access to arbitrary filesystem paths.
namespace diag {
static std::atomic<bool> running{false}, stopRequested{false};
static std::atomic<const char *> sourceName{"SIM"};
static char password[13] = {};
static char ssid[32] = {};
static WebServer *http = nullptr;
static uint32_t started = 0;
static const uint32_t WINDOW = 10 * 60 * 1000;

static void report() {
  File files[2];
  size_t sizes[2] = {};
  // Open both files under the logger lock; never hold it across network I/O.
  xSemaphoreTake(dlog::mtx, portMAX_DELAY);
  files[0] = LittleFS.open(dlog::OLD, "r");
  files[1] = LittleFS.open(dlog::PATH, "r");
  for (int i = 0; i < 2; ++i) if (files[i]) sizes[i] = files[i].size();
  xSemaphoreGive(dlog::mtx);
  String header = String("Pancake diagnostic report\nBuild: ") + __DATE__ + " " + __TIME__ +
    "\nSource: " + sourceName.load() + "\nBoot: " + dlog::bootNo +
    "\nUptime ms: " + millis() + "\nReset reason: " + (int)esp_reset_reason() +
    "\nFree heap: " + ESP.getFreeHeap() + "\nFree PSRAM: " + ESP.getFreePsram() +
    "\nFilesystem mounted: " + (dlog::fsOk ? "yes" : "no") +
    "\nFilesystem bytes used: " + LittleFS.usedBytes() + "\n--- LOG BEGIN ---\n";
  const char *end = "\n--- LOG END ---\n";
  http->sendHeader("Content-Disposition", "attachment; filename=pancake-diagnostics.txt");
  http->sendHeader("Cache-Control", "no-store");
  http->setContentLength(header.length() + sizes[0] + sizes[1] + strlen(end));
  http->send(200, "text/plain; charset=utf-8", "");
  auto client = http->client();
  bool ok = client.write((const uint8_t *)header.c_str(), header.length()) == header.length();
  uint8_t buf[1024];
  for (int i = 0; i < 2 && ok; ++i) {
    while (sizes[i] && client.connected() && !stopRequested && millis() - started < WINDOW) {
      xSemaphoreTake(dlog::mtx, portMAX_DELAY);
      size_t n = files[i].read(buf, min(sizes[i], sizeof buf));
      xSemaphoreGive(dlog::mtx);
      if (!n || client.write(buf, n) != n) { ok = false; break; }
      sizes[i] -= n;
      vTaskDelay(1);
    }
    if (sizes[i]) ok = false;
  }
  for (auto &f : files) if (f) f.close();
  if (ok) client.write((const uint8_t *)end, strlen(end));
  client.stop();
}
// Read persisted CSV files only. The recorder owns its RAM buffer; do not
// flush or mutate it from the HTTP task. At most one flush interval is missing.
static void driveReport() {
  File dir = LittleFS.open(drive::DIR);
  int ids[drive::FILES + 2], count = 0;
  if (dir) {
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
      if (count >= drive::FILES + 2) break;
      const char *name = f.name();
      const char *slash = strrchr(name, '/');
      if (slash) name = slash + 1;
      char *end;
      long id = strtol(name, &end, 10);
      if (end != name && !strcmp(end, ".csv") && id >= 0 && id <= INT_MAX) ids[count++] = id;
    }
    dir.close();
  }
  for (int i = 1; i < count; ++i) {
    int id = ids[i], j = i;
    while (j && ids[j-1] > id) { ids[j] = ids[j-1]; --j; }
    ids[j] = id;
  }
  File files[drive::FILES + 2];
  size_t sizes[drive::FILES + 2] = {};
  String header = String(drive::HEADER) + "\n";
  size_t total = header.length();
  for (int i = 0; i < count; ++i) {
    files[i] = LittleFS.open(drive::path(ids[i]), "r");
    if (!files[i]) continue;
    files[i].readStringUntil('\n');
    if (files[i].size() >= files[i].position()) sizes[i] = files[i].size() - files[i].position();
    total += sizes[i];
  }
  http->sendHeader("Content-Disposition", "attachment; filename=pancake-drive.csv");
  http->sendHeader("Cache-Control", "no-store");
  http->setContentLength(total);
  http->send(200, "text/csv", "");
  auto client = http->client();
  bool ok = client.write((const uint8_t *)header.c_str(), header.length()) == header.length();
  uint8_t buf[1024];
  for (int i = 0; i < count && ok; ++i) {
    while (sizes[i] && client.connected() && !stopRequested && millis() - started < WINDOW) {
      size_t n = files[i].read(buf, min(sizes[i], sizeof buf));
      if (!n || client.write(buf, n) != n) { ok = false; break; }
      sizes[i] -= n;
      vTaskDelay(1);
    }
    if (sizes[i]) ok = false;
  }
  for (auto &f : files) if (f) f.close();
  client.stop();
}
static void task(void *) {
  LOG("Diagnostic Wi-Fi starting: internal %u, largest %u",
      (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  WiFi.persistent(false);
  bool modeOk = WiFi.mode(WIFI_AP);
  if (modeOk && WiFi.softAP(ssid, password, 1, false, 1)) {
    LOG("Diagnostic Wi-Fi ready: %s at %s", ssid, WiFi.softAPIP().toString().c_str());
    WebServer web(80);
    http = &web;
    web.on("/", HTTP_GET, [] {
      http->sendHeader("Cache-Control", "no-store");
      http->send(200, "text/html", R"HTML(<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1"><title>Pancake diagnostics</title></head><body style="font:18px system-ui;max-width:36em;margin:2em auto;padding:1em"><h1>Pancake diagnostics</h1><p>Download the report and attach it to ChatGPT.</p><p><a href="/report">Download diagnostic report (.txt)</a></p><p><a href="/drive">Download driving CSV</a></p><p>Keep the gauge powered on until the download finishes.</p><h2>Recent logs</h2><pre id="logs" style="white-space:pre-wrap;overflow-wrap:anywhere;font-size:12px"></pre><script>async function refresh(){try{let r=await fetch("/tail",{cache:"no-store"});if(!r.ok)throw Error();document.getElementById("logs").textContent=await r.text()}catch(e){document.getElementById("logs").textContent="Connection unavailable"}finally{setTimeout(refresh,2000)}}refresh()</script></body></html>)HTML");
    });
    web.on("/report", HTTP_GET, report);
    web.on("/drive", HTTP_GET, driveReport);
    web.on("/tail", HTTP_GET, [] { http->sendHeader("Cache-Control", "no-store"); http->send(200, "text/plain; charset=utf-8", dlog::tail()); });
    web.begin();
    while (!stopRequested && millis() - started < WINDOW) {
      web.handleClient();
      vTaskDelay(pdMS_TO_TICKS(10));
    }
    web.stop();
    http = nullptr;
  } else LOG("Diagnostic Wi-Fi failed: %s, internal %u, largest %u",
      modeOk ? "AP config" : "radio init",
      (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  running = false;
  vTaskDelete(nullptr);
}
static void enable() {
  if (running) { stopRequested = true; return; }
  snprintf(ssid, sizeof ssid, "Pancake-%04X", (unsigned)(ESP.getEfuseMac() & 0xffff));
  snprintf(password, sizeof password, "%08lu", (unsigned long)(esp_random() % 100000000));
  started = millis();
  stopRequested = false;
  running = true;
  if (xTaskCreate(task, "wifi_diag", 8192, nullptr, 1, nullptr) != pdPASS) {
    running = false;
    LOG("Diagnostic Wi-Fi failed: task allocation");
  }
}
static void tick(const char *name) { sourceName = name; }
static String screen() {
  if (!running) return "";
  return String("Wi-Fi: ") + ssid + "\nPassword: " + password + "\nhttp://192.168.4.1";
}
} // namespace diag
