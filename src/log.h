#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <stdarg.h>
#include <atomic>

// Always-on debug log: Serial + last lines in RAM (DEBUG page) + file on flash.
namespace dlog {
static const int LINES = 14;
static const size_t MAX_FILE = 512 * 1024;  // two files, ~1 MB total
static const char *PATH = "/log.txt", *OLD = "/log1.txt";
static String ring[LINES];
static int head = 0;
static std::atomic<uint32_t> version{0};
static SemaphoreHandle_t mtx = nullptr;
static bool fsOk = false;
static int bootNo = 0;

static void logf(const char *fmt, ...) {
  char msg[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);
  char line[220];
  uint32_t t = millis();
  snprintf(line, sizeof line, "%lu.%03lu %s", t / 1000, t % 1000, msg);
  Serial.println(line);
  if (!mtx) return;
  xSemaphoreTake(mtx, portMAX_DELAY);
  ring[head] = line;
  head = (head + 1) % LINES;
  version++;
  if (fsOk) {
    File f = LittleFS.open(PATH, "a");
    if (f && f.size() > MAX_FILE) {
      f.close();
      LittleFS.remove(OLD);
      LittleFS.rename(PATH, OLD);
      f = LittleFS.open(PATH, "a");
    }
    if (f) { f.println(line); f.close(); }
  }
  xSemaphoreGive(mtx);
}

static void begin() {
  mtx = xSemaphoreCreateMutex();
  fsOk = LittleFS.begin(true);
  int boot = 1;
  if (fsOk) {
    File b = LittleFS.open("/boot.txt", "r");
    if (b) { boot = b.parseInt() + 1; b.close(); }
    b = LittleFS.open("/boot.txt", "w");
    if (b) { b.print(boot); b.close(); }
  }
  bootNo = boot;
  logf("=== boot %d (flash log %s) ===", boot, fsOk ? "ok" : "FAILED");
}

static String tail() {
  String s;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int i = 0; i < LINES; i++) {
    const String &l = ring[(head + i) % LINES];
    if (l.length()) { s += l; s += '\n'; }
  }
  xSemaphoreGive(mtx);
  return s;
}

// Return only new ring entries; report gaps when the consumer falls behind.
static String since(uint32_t &seen) {
  String s;
  xSemaphoreTake(mtx, portMAX_DELAY);
  uint32_t now = version.load(), count = now - seen;
  if (count > LINES) { s = "[live log gap]\n"; count = LINES; }
  for (uint32_t i = count; i > 0; --i) {
    s += ring[(head + LINES - i) % LINES]; s += '\n';
  }
  seen = now;
  xSemaphoreGive(mtx);
  return s;
}

static void dump(Stream &out) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  out.println("--- LOG BEGIN ---");
  for (const char *p : {OLD, PATH}) {
    File f = LittleFS.open(p, "r");
    if (!f) continue;
    uint8_t buf[256];
    while (int n = f.read(buf, sizeof buf)) out.write(buf, n);
    f.close();
  }
  out.println("--- LOG END ---");
  xSemaphoreGive(mtx);
}

static void clear() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  LittleFS.remove(OLD);
  LittleFS.remove(PATH);
  xSemaphoreGive(mtx);
  logf("log cleared");
}
}  // namespace dlog

#define LOG(...) dlog::logf(__VA_ARGS__)
