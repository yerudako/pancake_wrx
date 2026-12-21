#pragma once
// Drive recorder: real-car readings 5x a second to flash, as CSV.
// Keeps the newest FILES x FILE_MAX bytes (~2 MB, ~1.5 h); the oldest file is deleted first.
#include <LittleFS.h>
#include "data_source.h"
#include "gforce.h"
#include "log.h"

namespace drive {
static const char *DIR = "/drive";
static const int FILES = 8;
static const size_t FILE_MAX = 256 * 1024;
static const char *HEADER = "boot,time_s,car,boost_psi,coolant_c,afr,volts,wastegate_pct,injector_pct,rpm,gear,intake_c,side_g,fwd_g";
static int cur = -1;  // number of the file being written
static String buf;

static String path(int n) { return String(DIR) + "/" + n + ".csv"; }

// Oldest and newest file numbers on flash (-1 if none).
static void range(int &lo, int &hi) {
  lo = hi = -1;
  File d = LittleFS.open(DIR);
  if (!d) return;
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    int n = atoi(f.name());
    if (lo < 0 || n < lo) lo = n;
    if (n > hi) hi = n;
  }
}

static void begin() {
  LittleFS.mkdir(DIR);
  int lo, hi;
  range(lo, hi);
  cur = hi + 1;  // each boot starts a fresh file
}

static void flush() {
  if (!buf.length() || cur < 0) return;
  File f = LittleFS.open(path(cur), "a");
  if (f && f.size() == 0) f.println(HEADER);
  size_t size = 0;
  if (f) { f.print(buf); size = f.size(); f.close(); }
  buf = "";
  if (size >= FILE_MAX) cur++;
  int lo, hi;
  range(lo, hi);
  for (int n = lo; n >= 0 && n <= cur - FILES; n++) LittleFS.remove(path(n));
}

static void add(const char *car, const Metrics &m) {
  char line[160];
  snprintf(line, sizeof line, "%d,%.1f,%s,%.1f,%.0f,%.1f,%.2f,%.0f,%.0f,%.0f,%d,%.0f,%.2f,%.2f\n",
           dlog::bootNo, millis() / 1000.0f, car, m.boostPsi, m.coolantC, m.afr, m.volts, m.wgdc, m.idc,
           m.rpm, m.gear, m.iatC, gforce::lat, gforce::lon);
  buf += line;
}

// Call often; writes to flash every 5 s so a power cut loses at most that much.
static void tick() {
  static uint32_t last = 0;
  if (millis() - last < 5000) return;
  last = millis();
  flush();
}

static void dump(Stream &out) {
  flush();
  int lo, hi;
  range(lo, hi);
  out.println("--- DRIVE BEGIN ---");
  out.println(HEADER);
  for (int n = lo; n >= 0 && n <= hi; n++) {
    File f = LittleFS.open(path(n), "r");
    if (!f) continue;
    f.readStringUntil('\n');  // skip per-file header
    uint8_t b[512];
    while (int k = f.read(b, sizeof b)) out.write(b, k);
    f.close();
  }
  out.println("--- DRIVE END ---");
}

static void clear() {
  int lo, hi;
  range(lo, hi);
  for (int n = lo; n >= 0 && n <= hi; n++) LittleFS.remove(path(n));
  buf = "";
  LOG("drive log cleared");
}
}  // namespace drive
