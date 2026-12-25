#include <Arduino.h>
#include <Wire.h>
#include <lvgl.h>
#include <Arduino_GFX_Library.h>
#include <TouchDrvCSTXXX.hpp>
#include <Preferences.h>
#include "board.h"
#include "data_source.h"
#include "detect.h"
#include "log.h"
#include "subaru.h"
#include "mini.h"
#include "sound.h"
#include "gforce.h"
#include "drivelog.h"
#include "wifi_diag.h"

extern "C" {
LV_FONT_DECLARE(dial_14)
LV_FONT_DECLARE(dial_20)
LV_FONT_DECLARE(dial_28)
LV_FONT_DECLARE(dial_48)
}

static Arduino_DataBus *bus = new Arduino_ESP32QSPI(PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2, PIN_LCD_D3);
static Arduino_CO5300 *gfx = new Arduino_CO5300(bus, PIN_LCD_RST, 0, LCD_W, LCD_H, 6, 0, 0, 0);
static TouchDrvCST92xx touch;
static volatile bool touchIrq = false;

static SimSource sim;
static SubaruSource subaru;
static MiniSource mini;
static DataSource *source = &sim;
static Metrics m;
static float peakBoost = -99;

// Mode chosen on the MODE page, kept across reboots.
enum Mode : uint8_t { MODE_AUTO, MODE_SUBARU, MODE_MINI };
static const char *const modeNames[] = {"AUTO", "SUBARU", "MINI"};
static Preferences prefs;
static uint8_t mode = MODE_AUTO;

// ---------- LVGL glue ----------
static void flushCb(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *px) {
  gfx->draw16bitRGBBitmap(a->x1, a->y1, (uint16_t *)&px->full, a->x2 - a->x1 + 1, a->y2 - a->y1 + 1);
  lv_disp_flush_ready(d);
}

// CO5300 needs even-aligned windows.
static void rounderCb(lv_disp_drv_t *, lv_area_t *a) {
  a->x1 &= ~1; a->y1 &= ~1;
  a->x2 |= 1;  a->y2 |= 1;
}

static void touchCb(lv_indev_drv_t *, lv_indev_data_t *data) {
  int16_t x[1], y[1];
  if (touchIrq || digitalRead(PIN_TP_INT) == LOW) {
    touchIrq = false;
    if (touch.getPoint(x, y, 1)) {
      data->state = LV_INDEV_STATE_PR;
      data->point.x = x[0];
      data->point.y = y[0];
      return;
    }
  }
  data->state = LV_INDEV_STATE_REL;
}

// ---------- UI ----------
static const lv_color_t C_BG = lv_color_black();
static const int NPAGES = 7, G_PAGE = 4, DEBUG_PAGE = 5;
static const uint8_t pageCars[NPAGES] = {CAR_SUBARU, CAR_ALL, CAR_SUBARU, CAR_MINI, CAR_ALL, CAR_ALL, CAR_ALL};
static lv_obj_t *pages[NPAGES];
static int page = 0;

static lv_obj_t *boostArc, *boostVal, *boostPeak;
static lv_obj_t *ovCoolant, *ovIat, *ovAfr, *ovVolts, *srcLbl;
static lv_obj_t *rpmArc, *rpmVal, *gearVal;
static lv_obj_t *wgVal, *injVal;
static lv_obj_t *debugLbl, *wifiLbl, *wifiBtnLbl;
static lv_obj_t *gDot, *gVal, *gPeak;
static const int G_R = 140;  // pixels per 1 g

static lv_obj_t *mkPage() {
  lv_obj_t *p = lv_obj_create(lv_scr_act());
  lv_obj_remove_style_all(p);
  lv_obj_set_size(p, LCD_W, LCD_H);
  lv_obj_clear_flag(p, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_EVENT_BUBBLE);
  return p;
}

static lv_obj_t *mkLabel(lv_obj_t *parent, const lv_font_t *f, lv_color_t c, lv_align_t al, int x, int y, const char *txt) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c, 0);
  lv_label_set_text(l, txt);
  lv_obj_align(l, al, x, y);
  lv_obj_add_flag(l, LV_OBJ_FLAG_EVENT_BUBBLE);
  return l;
}

static void showPage(int i) {
  for (int k = 0; k < NPAGES; k++) lv_obj_add_flag(pages[k], LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
  page = i;
}

// Next page that the current source has data for.
static void nextPage(int from) {
  for (int k = 1; k <= NPAGES; k++) {
    int i = (from + k) % NPAGES;
    if (pageCars[i] & source->cars()) { showPage(i); return; }
  }
}

static void setSource(DataSource *s) {
  source = s;
  LOG("mode -> %s", source->name());
  source->begin();
  lv_label_set_text(srcLbl, source->name());
  lv_obj_t *vals[] = {boostVal, ovCoolant, ovIat, ovAfr, ovVolts, wgVal, injVal, rpmVal};
  for (lv_obj_t *v : vals) lv_label_set_text(v, "--");
  nextPage(NPAGES - 1);
}

static void onTap(lv_event_t *) { nextPage(page); }

static void onLongPress(lv_event_t *) {
  if (page == DEBUG_PAGE) LOG("===== MARK (long-press) =====");
  else if (page == G_PAGE) { gforce::calibrate(); sound::beep(); }
  else peakBoost = -99;
}

static void onModeBtn(lv_event_t *e) {
  uint8_t chosen = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
  if (chosen == mode) return;
  prefs.putUChar("mode", chosen);
  LOG("mode set to %s, restarting", modeNames[chosen]);
  delay(100);
  ESP.restart();
}

static lv_obj_t *mkArc(lv_obj_t *parent, int lo, int hi) {
  lv_obj_t *a = lv_arc_create(parent);
  lv_obj_set_size(a, 440, 440);
  lv_obj_center(a);
  lv_arc_set_bg_angles(a, 135, 45);
  lv_arc_set_range(a, lo, hi);
  lv_obj_remove_style(a, nullptr, LV_PART_KNOB);
  lv_obj_clear_flag(a, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(a, 28, LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, 28, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, lv_color_hex(0x202020), LV_PART_MAIN);
  lv_obj_add_flag(a, LV_OBJ_FLAG_EVENT_BUBBLE);
  return a;
}

static void mkGrid(lv_obj_t *page, const char *const names[4], lv_obj_t **vals[4]) {
  for (int i = 0; i < 4; i++) {
    int x = (i % 2) ? 95 : -95, y = (i / 2) ? 70 : -70;
    mkLabel(page, &dial_14, lv_color_hex(0x9a9a9a), LV_ALIGN_CENTER, x, y - 40, names[i]);
    *vals[i] = mkLabel(page, &dial_48, lv_color_white(), LV_ALIGN_CENTER, x, y + 5, "--");
  }
}

static void buildUi() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, C_BG, 0);
  lv_obj_add_event_cb(scr, onTap, LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_add_event_cb(scr, onLongPress, LV_EVENT_LONG_PRESSED, nullptr);

  // Page 0: boost
  pages[0] = mkPage();
  boostArc = mkArc(pages[0], -150, 250);
  mkLabel(pages[0], &dial_28, lv_color_hex(0x9a9a9a), LV_ALIGN_CENTER, 0, -95, "BOOST");
  boostVal = mkLabel(pages[0], &dial_48, lv_color_white(), LV_ALIGN_CENTER, 0, -15, "--");
  mkLabel(pages[0], &dial_20, lv_color_hex(0x9a9a9a), LV_ALIGN_CENTER, 0, 60, "psi");
  boostPeak = mkLabel(pages[0], &dial_20, lv_color_hex(0xffb000), LV_ALIGN_CENTER, 0, 120, "peak --");

  // Page 1: overview (both cars)
  pages[1] = mkPage();
  const char *const names[] = {"COOLANT C", "INTAKE C", "AFR", "VOLTS"};
  lv_obj_t **vals[] = {&ovCoolant, &ovIat, &ovAfr, &ovVolts};
  mkGrid(pages[1], names, vals);

  // Page 2: wastegate + injector duty
  pages[2] = mkPage();
  mkLabel(pages[2], &dial_20, lv_color_hex(0x9a9a9a), LV_ALIGN_CENTER, 0, -110, "WASTEGATE %");
  wgVal = mkLabel(pages[2], &dial_48, lv_color_white(), LV_ALIGN_CENTER, 0, -60, "--");
  mkLabel(pages[2], &dial_20, lv_color_hex(0x9a9a9a), LV_ALIGN_CENTER, 0, 30, "INJECTOR %");
  injVal = mkLabel(pages[2], &dial_48, lv_color_white(), LV_ALIGN_CENTER, 0, 80, "--");

  // Page 3: Mini RPM + gear
  pages[3] = mkPage();
  rpmArc = mkArc(pages[3], 0, 140);
  mkLabel(pages[3], &dial_28, lv_color_hex(0x9a9a9a), LV_ALIGN_CENTER, 0, -95, "RPM");
  rpmVal = mkLabel(pages[3], &dial_48, lv_color_white(), LV_ALIGN_CENTER, 0, -15, "--");
  mkLabel(pages[3], &dial_20, lv_color_hex(0x9a9a9a), LV_ALIGN_CENTER, 0, 60, "gear");
  gearVal = mkLabel(pages[3], &dial_28, lv_color_hex(0xffb000), LV_ALIGN_CENTER, 0, 110, "-");

  // Page 4: G-force (all modes)
  pages[4] = mkPage();
  for (int r : {G_R / 2, G_R}) {
    lv_obj_t *c = lv_obj_create(pages[4]);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, 2 * r, 2 * r);
    lv_obj_center(c);
    lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(c, 2, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(0x303030), 0);
    lv_obj_add_flag(c, LV_OBJ_FLAG_EVENT_BUBBLE);
  }
  for (int v = 0; v < 2; v++) {
    lv_obj_t *l = lv_obj_create(pages[4]);
    lv_obj_remove_style_all(l);
    lv_obj_set_size(l, v ? 2 : 2 * G_R, v ? 2 * G_R : 2);
    lv_obj_center(l);
    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(l, lv_color_hex(0x303030), 0);
    lv_obj_add_flag(l, LV_OBJ_FLAG_EVENT_BUBBLE);
  }
  mkLabel(pages[4], &dial_20, lv_color_hex(0x9a9a9a), LV_ALIGN_CENTER, 0, -195, "G-FORCE");
  gVal = mkLabel(pages[4], &dial_28, lv_color_white(), LV_ALIGN_CENTER, -50, 168, "0.00");
  gPeak = mkLabel(pages[4], &dial_20, lv_color_hex(0xffb000), LV_ALIGN_CENTER, 55, 170, "pk 0.00");
  gDot = lv_obj_create(pages[4]);
  lv_obj_remove_style_all(gDot);
  lv_obj_set_size(gDot, 30, 30);
  lv_obj_set_style_radius(gDot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(gDot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(gDot, lv_color_hex(0x00a0ff), 0);
  lv_obj_add_flag(gDot, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_center(gDot);

  // Page 5: debug log tail (all modes)
  pages[5] = mkPage();
  mkLabel(pages[5], &dial_14, lv_color_hex(0x00a0ff), LV_ALIGN_TOP_MID, 0, 48, "DEBUG  (hold = mark)");
  debugLbl = lv_label_create(pages[5]);
  // Keep the top corners inside the round display, not just its square bounds.
  lv_obj_set_size(debugLbl, 320, 180);
  lv_label_set_long_mode(debugLbl, LV_LABEL_LONG_CLIP);
  lv_obj_set_style_text_font(debugLbl, &dial_14, 0);
  lv_obj_set_style_text_color(debugLbl, lv_color_white(), 0);
  lv_obj_set_style_text_line_space(debugLbl, 3, 0);
  lv_obj_align(debugLbl, LV_ALIGN_TOP_MID, 0, 90);
  lv_label_set_text(debugLbl, "");
  lv_obj_add_flag(debugLbl, LV_OBJ_FLAG_EVENT_BUBBLE);
  wifiLbl = mkLabel(pages[5], &dial_14, lv_color_hex(0x00a0ff), LV_ALIGN_TOP_MID, 0, 278, "");
  lv_obj_set_size(wifiLbl, 300, 60);
  lv_obj_set_style_text_align(wifiLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_line_space(wifiLbl, 3, 0);
  lv_obj_t *wifiBtn = lv_btn_create(pages[5]);
  lv_obj_set_size(wifiBtn, 260, 64);
  lv_obj_align(wifiBtn, LV_ALIGN_TOP_MID, 0, 344);
  lv_obj_clear_flag(wifiBtn, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_add_event_cb(wifiBtn, [](lv_event_t *) { diag::enable(); }, LV_EVENT_CLICKED, nullptr);
  wifiBtnLbl = lv_label_create(wifiBtn);
  lv_obj_set_style_text_font(wifiBtnLbl, &dial_20, 0);
  lv_label_set_text(wifiBtnLbl, "Enable Wi-Fi");
  lv_obj_center(wifiBtnLbl);

  // Page 6: choose mode (saved, then restart)
  pages[6] = mkPage();
  mkLabel(pages[6], &dial_20, lv_color_hex(0x9a9a9a), LV_ALIGN_TOP_MID, 0, 50, "MODE");
  for (int i = 0; i < 3; i++) {
    lv_obj_t *b = lv_btn_create(pages[6]);
    lv_obj_set_size(b, 240, 80);
    lv_obj_align(b, LV_ALIGN_CENTER, 0, (i - 1) * 100);
    lv_obj_set_style_radius(b, 40, 0);
    lv_obj_set_style_bg_color(b, i == mode ? lv_color_hex(0x00a0ff) : lv_color_hex(0x303030), 0);
    lv_obj_add_event_cb(b, onModeBtn, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    lv_obj_t *t = lv_label_create(b);
    lv_obj_set_style_text_font(t, &dial_28, 0);
    lv_label_set_text(t, modeNames[i]);
    lv_obj_center(t);
  }

  srcLbl = mkLabel(scr, &dial_14, lv_color_hex(0x00a0ff), LV_ALIGN_BOTTOM_MID, 0, -30, "");
  showPage(0);
}

static void setColored(lv_obj_t *l, const char *fmt, float v, bool warn, bool bad) {
  if (isnan(v)) { lv_label_set_text(l, "--"); warn = bad = false; }
  else lv_label_set_text_fmt(l, fmt, v);
  lv_obj_set_style_text_color(l, bad ? lv_color_hex(0xff3030) : warn ? lv_color_hex(0xffb000) : lv_color_white(), 0);
}

static void updateG() {
  float g = sqrtf(gforce::lat * gforce::lat + gforce::lon * gforce::lon);
  float k = g > 1.1f ? 1.1f / g : 1;  // keep the dot on screen
  lv_obj_align(gDot, LV_ALIGN_CENTER, (int)(gforce::lat * k * G_R), (int)(-gforce::lon * k * G_R));
  lv_obj_set_style_bg_color(gDot, g > 0.8f ? lv_color_hex(0xff3030) : g > 0.4f ? lv_color_hex(0xffb000) : lv_color_hex(0x00a0ff), 0);
  lv_label_set_text_fmt(gVal, "%.2f g", g);
  lv_label_set_text_fmt(gPeak, "pk %.2f", gforce::peak);
}

static void updateUi() {
  peakBoost = max(peakBoost, m.boostPsi);
  lv_arc_set_value(boostArc, isnan(m.boostPsi) ? -150 : (int)(m.boostPsi * 10));
  lv_obj_set_style_arc_color(boostArc, m.boostPsi > 20 ? lv_color_hex(0xff3030) : m.boostPsi > 0 ? lv_color_hex(0xffb000) : lv_color_hex(0x00a0ff), LV_PART_INDICATOR);
  if (isnan(m.boostPsi)) lv_label_set_text(boostVal, "--");
  else lv_label_set_text_fmt(boostVal, "%.1f", m.boostPsi);
  lv_label_set_text_fmt(boostPeak, "peak %.1f", peakBoost);


  bool wrx = source->cars() & CAR_SUBARU;
  setColored(ovCoolant, "%.0f", m.coolantC, m.coolantC < (wrx ? 70 : 60) || m.coolantC > 100, m.coolantC > 108);
  setColored(ovIat, "%.0f", m.iatC, m.iatC > 50, m.iatC > 65);
  if (wrx) setColored(ovAfr, "%.1f", m.afr, m.boostPsi > 5 && m.afr > 11.8f, m.boostPsi > 5 && m.afr > 12.5f);
  else setColored(ovAfr, "%.1f", m.afr, m.afr > 15.5f, m.afr > 16.5f);
  setColored(ovVolts, "%.1f", m.volts, m.volts < 13.0f || m.volts > 14.8f, m.volts < 12.0f);

  setColored(wgVal, "%.0f", m.wgdc, m.wgdc > 90, false);
  setColored(injVal, "%.0f", m.idc, m.idc > 85, m.idc > 95);

  // R1 redline is ~13,750 rpm; shift light from 12,500.
  lv_arc_set_value(rpmArc, isnan(m.rpm) ? 0 : (int)(m.rpm / 100));
  lv_obj_set_style_arc_color(rpmArc, m.rpm > 12500 ? lv_color_hex(0xff3030) : m.rpm > 10000 ? lv_color_hex(0xffb000) : lv_color_hex(0x00a0ff), LV_PART_INDICATOR);
  setColored(rpmVal, "%.0f", m.rpm, m.rpm > 10000, m.rpm > 12500);
  if (m.gear > 0) lv_label_set_text_fmt(gearVal, "%d", m.gear); else lv_label_set_text(gearVal, m.gear ? "-" : "N");
}

void setup() {
  Serial.begin(115200);
  dlog::begin();
  drive::begin();
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);

  if (!gfx->begin()) Serial.println("display init failed");
  gfx->fillScreen(RGB565_BLACK);
  gfx->setBrightness(200);

  touch.setPins(PIN_TP_RST, PIN_TP_INT);
  if (touch.begin(Wire, 0x5A, PIN_I2C_SDA, PIN_I2C_SCL)) {
    touch.setMaxCoordinates(LCD_W, LCD_H);
    touch.setMirrorXY(true, true);
    pinMode(PIN_TP_INT, INPUT_PULLUP);
    attachInterrupt(PIN_TP_INT, [] { touchIrq = true; }, FALLING);
  } else {
    Serial.println("touch init failed");
  }

  lv_init();
  static lv_disp_draw_buf_t drawBuf;
  // Smaller DMA strips leave internal RAM for simultaneous BLE and Wi-Fi.
  const size_t n = LCD_W * LCD_H / 20;
  lv_color_t *b1 = (lv_color_t *)heap_caps_malloc(n * sizeof(lv_color_t), MALLOC_CAP_DMA);
  lv_color_t *b2 = (lv_color_t *)heap_caps_malloc(n * sizeof(lv_color_t), MALLOC_CAP_DMA);
  lv_disp_draw_buf_init(&drawBuf, b1, b2, n);

  static lv_disp_drv_t dispDrv;
  lv_disp_drv_init(&dispDrv);
  dispDrv.hor_res = LCD_W;
  dispDrv.ver_res = LCD_H;
  dispDrv.flush_cb = flushCb;
  dispDrv.rounder_cb = rounderCb;
  dispDrv.draw_buf = &drawBuf;
  lv_disp_drv_register(&dispDrv);

  static lv_indev_drv_t indevDrv;
  lv_indev_drv_init(&indevDrv);
  indevDrv.type = LV_INDEV_TYPE_POINTER;
  indevDrv.read_cb = touchCb;
  lv_indev_drv_register(&indevDrv);

  prefs.begin("pancake");
  mode = prefs.getUChar("mode", MODE_AUTO);
  if (mode > MODE_MINI) mode = MODE_AUTO;
  if (mode == MODE_MINI) r1::forced = true;
  LOG("boot mode %s", modeNames[mode]);

  gforce::begin();
  sound::begin();
  sound::beep();
  buildUi();
  setSource(mode != MODE_SUBARU && MiniSource::detect() ? (DataSource *)&mini : &sim);
  if (source == &sim) startDetection();
  Serial.println("wrx-gauge ready");
}

void loop() {
  static uint32_t lastUi = 0;
  static String serialCmd;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { serialCmd += c; continue; }
    if (serialCmd == "log") dlog::dump(Serial);
    else if (serialCmd == "wifi") diag::enable();
    else if (serialCmd == "clear") dlog::clear();
    else if (serialCmd == "kdiag") Serial.println(r1::diagnostics(true));
    else if (serialCmd == "mini") r1::forced = true;
    else if (serialCmd == "beep") sound::beep();
    else if (serialCmd == "drive") drive::dump(Serial);
    else if (serialCmd == "driveclear") drive::clear();
    serialCmd = "";
  }
  static uint32_t lastMiniCheck = 0;
  if (source == &sim && mode == MODE_AUTO && millis() - lastMiniCheck > 2000) {
    lastMiniCheck = millis();
    if (MiniSource::detect()) { m = Metrics(); setSource(&mini); }
  }
  if (source == &sim && obdlinkSeen) {
    m = Metrics();
    setSource(&subaru);
  }
  source->poll(m);
  if (m.valid && millis() - lastUi > 50) {
    lastUi = millis();
    updateUi();
  }
  static uint32_t lastG = 0;
  if (millis() - lastG >= 20) {
    lastG = millis();
    gforce::poll();
    if (page == G_PAGE) updateG();
  }
  static uint32_t lastRec = 0;
  if (source != &sim && m.valid && millis() - lastRec >= 200) {
    lastRec = millis();
    drive::add(source->name(), m);
  }
  drive::tick();
  diag::tick(source->name());
  if (page == DEBUG_PAGE) {
    static uint32_t lastDebug = 0;
    if (millis() - lastDebug >= 250) {
      lastDebug = millis();
      String logs = dlog::tail();
      // Keep the newest entries visible in the space above Wi-Fi controls.
      int lines = 0;
      for (int i = logs.length() - 1; i >= 0; --i) {
        if (logs[i] == '\n' && ++lines > (source == &mini ? 6 : 9)) { logs = logs.substring(i + 1); break; }
      }
      if (source == &mini) logs = r1::diagnostics(false) + "\n" + logs;
      if (logs != lv_label_get_text(debugLbl)) lv_label_set_text(debugLbl, logs.c_str());
      String status = diag::screen();
      if (status != lv_label_get_text(wifiLbl)) lv_label_set_text(wifiLbl, status.c_str());
      const char *label = diag::running ? "Disable Wi-Fi" : "Enable Wi-Fi";
      if (strcmp(label, lv_label_get_text(wifiBtnLbl))) lv_label_set_text(wifiBtnLbl, label);
    }
  }
  lv_timer_handler();
  delay(5);
}
