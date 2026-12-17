#include "displayapp/screens/WatchFaceTerminal.h"

#include <lvgl/lvgl.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "components/battery/BatteryController.h"
#include "components/ble/BleController.h"
#include "components/ble/NotificationManager.h"
#include "components/heartrate/HeartRateController.h"
#include "components/motion/MotionController.h"
#include "components/settings/Settings.h"

using namespace Pinetime::Applications::Screens;

namespace {
  struct ThemeSpec {
    uint32_t bgHex;
    uint32_t cardHex;
    uint32_t frameHex;
    uint32_t primaryHex;
    uint32_t secondaryHex;
    uint32_t statusHex;
    uint32_t textHex;
    const char* idleHeader;
  };

  constexpr ThemeSpec kThemes[] = {
    {0x030508, 0x0B1017, 0x1E3A5F, 0x38BDF8, 0xF59E0B, 0x10B981, 0xF0F9FF, "> KIROS CYAN"},
    {0x020705, 0x071310, 0x14532D, 0x10B981, 0x38BDF8, 0x34D399, 0xECFDF5, "> KIROS EMR"},
    {0x070502, 0x140F07, 0x78350F, 0xF59E0B, 0x38BDF8, 0xFBBF24, 0xFFFBEB, "> STARK GOLD"},
    {0x080202, 0x160808, 0x7F1D1D, 0xEF4444, 0xF59E0B, 0xF87171, 0xFEF2F2, "> ULTRON MODE"},
  };
  constexpr uint8_t kThemeCount = sizeof(kThemes) / sizeof(kThemes[0]);

  struct DemoCard {
    const char* header;
    const char* body;
  };

  constexpr DemoCard kDemoCards[] = {
    {"> KIROS 1/4", "SYSTEMS NOMINAL\nCORE TEMP: 36C"},
    {"> KIROS 2/4", "TAP TIME: IST\nTAP CORE: THEME"},
    {"> KIROS 3/4", "LINK READY FOR\nNOTE 14 5G BLE"},
    {"> KIROS 4/4", "KIROS WATCH OS\nZERO-PC BUILD"},
  };
  constexpr uint8_t kDemoCount = sizeof(kDemoCards) / sizeof(kDemoCards[0]);

  constexpr lv_opa_t kPulseOpa[4] = {LV_OPA_40, LV_OPA_70, LV_OPA_COVER, LV_OPA_70};

  const lv_point_t kDeltaPts[5] = {{32, 12}, {46, 44}, {32, 36}, {18, 44}, {32, 12}};
  const lv_point_t kDeltaSpine[2] = {{32, 16}, {32, 34}};

  uint8_t gThemeIdx = 0;
  bool gIstOffset = false;
  uint8_t gDemoIdx = 0;
  bool gForceRefresh = false;
  uint8_t gPulseTick = 0;

  lv_obj_t* gContainer = nullptr;
  lv_obj_t* gBars[10] = {};
  lv_obj_t* gCoreOuter = nullptr;
  lv_obj_t* gCoreRing = nullptr;
  lv_obj_t* gCoreTicks[4] = {};
  lv_obj_t* gDeltaLine = nullptr;
  lv_obj_t* gSpineLine = nullptr;
  lv_obj_t* gChatBox = nullptr;
  lv_obj_t* gLabelBrand = nullptr;
  lv_obj_t* gLabelDate = nullptr;
  lv_obj_t* gLabelSteps = nullptr;
  lv_obj_t* gLabelHr = nullptr;
  lv_obj_t* gLabelTime = nullptr;
  lv_obj_t* gLabelChatHdr = nullptr;
  lv_obj_t* gLabelChatBody = nullptr;
  lv_obj_t* gLabelBle = nullptr;
  lv_obj_t* gLabelBat = nullptr;
  lv_obj_t* gDot = nullptr;

  lv_obj_t* MakeBar(lv_obj_t* parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, lv_color_t color) {
    lv_obj_t* bar = lv_obj_create(parent, nullptr);
    lv_obj_set_pos(bar, x, y);
    lv_obj_set_size(bar, w, h);
    lv_obj_set_click(bar, false);
    lv_obj_set_style_local_bg_color(bar, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, color);
    lv_obj_set_style_local_bg_opa(bar, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
    lv_obj_set_style_local_border_width(bar, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 0);
    lv_obj_set_style_local_radius(bar, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 0);
    return bar;
  }

  void ApplyTheme() {
    const ThemeSpec& t = kThemes[gThemeIdx % kThemeCount];
    lv_color_t bg = lv_color_hex(t.bgHex);
    lv_color_t card = lv_color_hex(t.cardHex);
    lv_color_t frame = lv_color_hex(t.frameHex);
    lv_color_t primary = lv_color_hex(t.primaryHex);
    lv_color_t secondary = lv_color_hex(t.secondaryHex);
    lv_color_t status = lv_color_hex(t.statusHex);
    lv_color_t text = lv_color_hex(t.textHex);

    if (gContainer != nullptr) {
      lv_obj_set_style_local_bg_color(gContainer, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, bg);
      lv_obj_set_style_local_border_color(gContainer, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, frame);
    }
    for (size_t i = 0; i < 10; ++i) {
      if (gBars[i] != nullptr) {
        lv_color_t c = (i == 8) ? primary : secondary;
        lv_obj_set_style_local_bg_color(gBars[i], LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, c);
      }
    }
    if (gCoreOuter != nullptr) {
      lv_obj_set_style_local_border_color(gCoreOuter, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, primary);
    }
    if (gCoreRing != nullptr) {
      lv_obj_set_style_local_border_color(gCoreRing, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, secondary);
    }
    for (size_t i = 0; i < 4; ++i) {
      if (gCoreTicks[i] != nullptr) {
        lv_obj_set_style_local_bg_color(gCoreTicks[i], LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, secondary);
      }
    }
    if (gDeltaLine != nullptr) {
      lv_obj_set_style_local_line_color(gDeltaLine, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, text);
    }
    if (gSpineLine != nullptr) {
      lv_obj_set_style_local_line_color(gSpineLine, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, primary);
    }
    if (gChatBox != nullptr) {
      lv_obj_set_style_local_bg_color(gChatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, card);
      lv_obj_set_style_local_border_color(gChatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, primary);
    }
    if (gLabelBrand != nullptr) {
      lv_obj_set_style_local_text_color(gLabelBrand, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, primary);
    }
    if (gLabelTime != nullptr) {
      lv_obj_set_style_local_text_color(gLabelTime, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, text);
    }
    if (gLabelDate != nullptr) {
      lv_obj_set_style_local_text_color(gLabelDate, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, secondary);
    }
    if (gLabelHr != nullptr) {
      lv_obj_set_style_local_text_color(gLabelHr, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, secondary);
    }
    if (gLabelSteps != nullptr) {
      lv_obj_set_style_local_text_color(gLabelSteps, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, primary);
    }
    if (gLabelChatHdr != nullptr) {
      lv_obj_set_style_local_text_color(gLabelChatHdr, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, secondary);
    }
    if (gLabelChatBody != nullptr) {
      lv_obj_set_style_local_text_color(gLabelChatBody, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, status);
    }
    if (gLabelBle != nullptr) {
      lv_obj_set_style_local_text_color(gLabelBle, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, secondary);
    }
    if (gLabelBat != nullptr) {
      lv_obj_set_style_local_text_color(gLabelBat, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, status);
    }
    if (gDot != nullptr) {
      lv_obj_set_style_local_bg_color(gDot, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, primary);
    }
  }

  void OnCoreClick(lv_obj_t* obj, lv_event_t event) {
    (void) obj;
    if (event != LV_EVENT_CLICKED) {
      return;
    }
    gThemeIdx = static_cast<uint8_t>((gThemeIdx + 1) % kThemeCount);
    ApplyTheme();
    gForceRefresh = true;
  }

  void OnTimeClick(lv_obj_t* obj, lv_event_t event) {
    (void) obj;
    if (event != LV_EVENT_CLICKED) {
      return;
    }
    gIstOffset = !gIstOffset;
    gForceRefresh = true;
  }

  void OnChatClick(lv_obj_t* obj, lv_event_t event) {
    (void) obj;
    if (event != LV_EVENT_CLICKED) {
      return;
    }
    gDemoIdx = static_cast<uint8_t>((gDemoIdx + 1) % (kDemoCount + 1));
    gForceRefresh = true;
  }

  void SanitizeAscii(const char* src, char* dst, size_t maxLen) {
    if (maxLen == 0) {
      return;
    }
    if (src == nullptr) {
      dst[0] = '\0';
      return;
    }
    size_t out = 0;
    bool prevSpace = true;
    for (size_t i = 0; src[i] != '\0' && out + 1 < maxLen; ++i) {
      unsigned char ch = static_cast<unsigned char>(src[i]);
      if (ch == '\r' || ch == '\n' || ch == '\t' || ch < 0x20 || ch > 0x7E) {
        ch = ' ';
      }
      if (ch == ' ') {
        if (!prevSpace) {
          dst[out++] = ' ';
          prevSpace = true;
        }
      } else {
        dst[out++] = static_cast<char>(ch);
        prevSpace = false;
      }
    }
    while (out > 0 && dst[out - 1] == ' ') {
      --out;
    }
    dst[out] = '\0';
  }
}

WatchFaceTerminal::WatchFaceTerminal(Controllers::DateTime& dateTimeController,
                                     const Controllers::Battery& batteryController,
                                     const Controllers::Ble& bleController,
                                     Controllers::NotificationManager& notificationManager,
                                     Controllers::Settings& settingsController,
                                     Controllers::HeartRateController& heartRateController,
                                     Controllers::MotionController& motionController,
                                     Controllers::SimpleWeatherService& weatherService)
  : dateTimeController {dateTimeController},
    batteryController {batteryController},
    bleController {bleController},
    notificationManager {notificationManager},
    settingsController {settingsController},
    heartRateController {heartRateController},
    motionController {motionController},
    weatherService {weatherService} {
  const ThemeSpec& t = kThemes[gThemeIdx % kThemeCount];
  lv_color_t primary = lv_color_hex(t.primaryHex);
  lv_color_t secondary = lv_color_hex(t.secondaryHex);

  container = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_pos(container, 0, 0);
  lv_obj_set_size(container, 240, 240);
  lv_obj_set_click(container, false);
  lv_obj_set_style_local_bg_opa(container, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
  lv_obj_set_style_local_border_width(container, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 1);
  lv_obj_set_style_local_radius(container, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 12);
  gContainer = container;

  // Compact tactical corner brackets (10px legs, clear of text)
  gBars[0] = MakeBar(container, 4, 4, 10, 2, secondary);
  gBars[1] = MakeBar(container, 4, 4, 2, 10, secondary);
  gBars[2] = MakeBar(container, 226, 4, 10, 2, secondary);
  gBars[3] = MakeBar(container, 234, 4, 2, 10, secondary);
  gBars[4] = MakeBar(container, 4, 234, 10, 2, secondary);
  gBars[5] = MakeBar(container, 4, 226, 2, 10, secondary);
  gBars[6] = MakeBar(container, 226, 234, 10, 2, secondary);
  gBars[7] = MakeBar(container, 234, 226, 2, 10, secondary);

  // Top bar: status dot | KIROS | STB/BLE | BAT%
  weather = lv_obj_create(container, nullptr);
  lv_obj_set_pos(weather, 16, 16);
  lv_obj_set_size(weather, 7, 7);
  lv_obj_set_click(weather, false);
  lv_obj_set_style_local_radius(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_RADIUS_CIRCLE);
  lv_obj_set_style_local_border_width(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 0);
  lv_obj_set_style_local_bg_opa(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
  gDot = weather;

  labelPrompt1 = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_font(labelPrompt1, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(labelPrompt1, "KIROS");
  lv_obj_set_pos(labelPrompt1, 27, 10);
  gLabelBrand = labelPrompt1;

  connectState = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_font(connectState, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(connectState, "STB");
  lv_obj_set_pos(connectState, 108, 10);
  gLabelBle = connectState;

  batteryValue = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_font(batteryValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(batteryValue, "--%");
  lv_obj_align(batteryValue, container, LV_ALIGN_IN_TOP_RIGHT, -16, 10);
  gLabelBat = batteryValue;

  gBars[8] = MakeBar(container, 12, 35, 216, 2, primary);

  // Left block: Clock (tap to toggle UTC/IST) + Date
  labelTime = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_font(labelTime, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_42);
  lv_label_set_text_static(labelTime, "00:00");
  lv_obj_set_pos(labelTime, 14, 43);
  lv_obj_set_click(labelTime, true);
  lv_obj_set_ext_click_area(labelTime, 4, 8, 6, 8);
  lv_obj_set_event_cb(labelTime, OnTimeClick);
  gLabelTime = labelTime;

  labelDate = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_font(labelDate, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(labelDate, "--- -- ---");
  lv_obj_set_pos(labelDate, 14, 88);
  gLabelDate = labelDate;

  // Right block: Interactive Vector Delta Core Reactor (tap to cycle theme)
  lv_obj_t* coreBox = lv_obj_create(container, nullptr);
  lv_obj_set_pos(coreBox, 162, 42);
  lv_obj_set_size(coreBox, 64, 64);
  lv_obj_set_style_local_bg_opa(coreBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_TRANSP);
  lv_obj_set_style_local_border_width(coreBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 0);
  lv_obj_set_style_local_pad_all(coreBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 0);
  lv_obj_set_click(coreBox, true);
  lv_obj_set_ext_click_area(coreBox, 6, 6, 4, 4);
  lv_obj_set_event_cb(coreBox, OnCoreClick);

  gCoreOuter = lv_obj_create(coreBox, nullptr);
  lv_obj_set_pos(gCoreOuter, 4, 4);
  lv_obj_set_size(gCoreOuter, 56, 56);
  lv_obj_set_click(gCoreOuter, false);
  lv_obj_set_style_local_bg_opa(gCoreOuter, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_TRANSP);
  lv_obj_set_style_local_border_width(gCoreOuter, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 2);
  lv_obj_set_style_local_radius(gCoreOuter, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_RADIUS_CIRCLE);

  gCoreRing = lv_obj_create(coreBox, nullptr);
  lv_obj_set_pos(gCoreRing, 10, 10);
  lv_obj_set_size(gCoreRing, 44, 44);
  lv_obj_set_click(gCoreRing, false);
  lv_obj_set_style_local_bg_opa(gCoreRing, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_TRANSP);
  lv_obj_set_style_local_border_width(gCoreRing, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 2);
  lv_obj_set_style_local_border_opa(gCoreRing, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
  lv_obj_set_style_local_radius(gCoreRing, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_RADIUS_CIRCLE);

  gCoreTicks[0] = MakeBar(coreBox, 31, 0, 2, 5, secondary);
  gCoreTicks[1] = MakeBar(coreBox, 31, 59, 2, 5, secondary);
  gCoreTicks[2] = MakeBar(coreBox, 0, 31, 5, 2, secondary);
  gCoreTicks[3] = MakeBar(coreBox, 59, 31, 5, 2, secondary);

  gSpineLine = lv_line_create(coreBox, nullptr);
  lv_line_set_points(gSpineLine, kDeltaSpine, 2);
  lv_obj_set_click(gSpineLine, false);
  lv_obj_set_style_local_line_width(gSpineLine, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, 2);
  lv_obj_set_style_local_line_rounded(gSpineLine, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, true);

  gDeltaLine = lv_line_create(coreBox, nullptr);
  lv_line_set_points(gDeltaLine, kDeltaPts, 5);
  lv_obj_set_click(gDeltaLine, false);
  lv_obj_set_style_local_line_width(gDeltaLine, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, 2);
  lv_obj_set_style_local_line_rounded(gDeltaLine, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, true);

  // Telemetry row
  heartbeatValue = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_font(heartbeatValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(heartbeatValue, "HR:--");
  lv_obj_set_pos(heartbeatValue, 14, 114);
  gLabelHr = heartbeatValue;

  stepValue = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_font(stepValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(stepValue, "ST:0");
  lv_obj_align(stepValue, container, LV_ALIGN_IN_TOP_RIGHT, -14, 114);
  gLabelSteps = stepValue;

  // Interactive KIROS BLE Chat Card (tap to cycle demo messages in InfiniEmu)
  gChatBox = lv_obj_create(container, nullptr);
  lv_obj_set_pos(gChatBox, 12, 138);
  lv_obj_set_size(gChatBox, 216, 86);
  lv_obj_set_click(gChatBox, true);
  lv_obj_set_event_cb(gChatBox, OnChatClick);
  lv_obj_set_style_local_bg_opa(gChatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
  lv_obj_set_style_local_border_width(gChatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 2);
  lv_obj_set_style_local_radius(gChatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 8);

  labelPrompt2 = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_font(labelPrompt2, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(labelPrompt2, t.idleHeader);
  lv_obj_set_pos(labelPrompt2, 20, 144);
  lv_obj_set_click(labelPrompt2, false);
  gLabelChatHdr = labelPrompt2;

  gBars[9] = MakeBar(container, 20, 167, 200, 1, secondary);

  notificationIcon = lv_label_create(container, nullptr);
  lv_label_set_long_mode(notificationIcon, LV_LABEL_LONG_BREAK);
  lv_obj_set_width(notificationIcon, 200);
  lv_obj_set_style_local_text_font(notificationIcon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(notificationIcon, "PROTO-1 ONLINE\nTAP CARD: DEMO");
  lv_obj_set_pos(notificationIcon, 20, 172);
  lv_obj_set_click(notificationIcon, false);
  gLabelChatBody = notificationIcon;

  ApplyTheme();
  taskRefresh = lv_task_create(RefreshTaskCallback, 250, LV_TASK_PRIO_MID, this);
  Refresh();
}

WatchFaceTerminal::~WatchFaceTerminal() {
  lv_task_del(taskRefresh);
  gContainer = nullptr;
  for (size_t i = 0; i < 10; ++i) {
    gBars[i] = nullptr;
  }
  gCoreOuter = nullptr;
  gCoreRing = nullptr;
  for (size_t i = 0; i < 4; ++i) {
    gCoreTicks[i] = nullptr;
  }
  gDeltaLine = nullptr;
  gSpineLine = nullptr;
  gChatBox = nullptr;
  gLabelBrand = nullptr;
  gLabelDate = nullptr;
  gLabelSteps = nullptr;
  gLabelHr = nullptr;
  gLabelTime = nullptr;
  gLabelChatHdr = nullptr;
  gLabelChatBody = nullptr;
  gLabelBle = nullptr;
  gLabelBat = nullptr;
  gDot = nullptr;
  lv_obj_clean(lv_scr_act());
}

void WatchFaceTerminal::Refresh() {
  const ThemeSpec& t = kThemes[gThemeIdx % kThemeCount];
  lv_color_t primary = lv_color_hex(t.primaryHex);
  lv_color_t secondary = lv_color_hex(t.secondaryHex);
  lv_color_t status = lv_color_hex(t.statusHex);
  lv_color_t text = lv_color_hex(t.textHex);

  const bool forced = gForceRefresh;
  gForceRefresh = false;

  // Breathing reactor pulse (updates every 500 ms)
  gPulseTick = static_cast<uint8_t>((gPulseTick + 1) % 8);
  if ((gPulseTick % 2 == 0) && gCoreRing != nullptr) {
    lv_obj_set_style_local_border_opa(gCoreRing, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, kPulseOpa[gPulseTick / 2]);
  }

  powerPresent = batteryController.IsPowerPresent();
  batteryPercentRemaining = batteryController.PercentRemaining();
  if (forced || batteryPercentRemaining.IsUpdated() || powerPresent.IsUpdated()) {
    int pct = batteryPercentRemaining.Get();
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    char batBuf[16];
    std::snprintf(batBuf, sizeof(batBuf), "%s%d%%", powerPresent.Get() ? "+" : "", pct);
    lv_label_set_text(batteryValue, batBuf);
    lv_obj_set_style_local_text_color(batteryValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, pct < 25 ? secondary : status);
    lv_obj_align(batteryValue, container, LV_ALIGN_IN_TOP_RIGHT, -16, 10);
  }

  bleState = bleController.IsConnected();
  bleRadioEnabled = bleController.IsRadioEnabled();
  if (forced || bleState.IsUpdated() || bleRadioEnabled.IsUpdated()) {
    if (bleState.Get()) {
      lv_label_set_text_static(connectState, "BLE");
      lv_obj_set_style_local_text_color(connectState, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, primary);
      lv_obj_set_style_local_bg_color(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, status);
    } else if (bleRadioEnabled.Get()) {
      lv_label_set_text_static(connectState, "STB");
      lv_obj_set_style_local_text_color(connectState, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, secondary);
      lv_obj_set_style_local_bg_color(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, primary);
    } else {
      lv_label_set_text_static(connectState, "OFF");
      lv_obj_set_style_local_text_color(connectState, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, lv_color_hex(0x94A3B8));
      lv_obj_set_style_local_bg_color(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, secondary);
    }
  }

  currentDateTime = std::chrono::time_point_cast<std::chrono::seconds>(dateTimeController.CurrentDateTime());
  bool timeTicked = forced || currentDateTime.IsUpdated();
  if (timeTicked) {
    int hour = static_cast<int>(dateTimeController.Hours());
    int minute = static_cast<int>(dateTimeController.Minutes());
    int dayDelta = 0;

    if (gIstOffset) {
      int totalMins = hour * 60 + minute + 330;
      if (totalMins >= 1440) {
        totalMins -= 1440;
        dayDelta = 1;
      }
      hour = totalMins / 60;
      minute = totalMins % 60;
    }

    const char* ampm = "";
    char timeBuf[16];
    if (settingsController.GetClockType() == Controllers::Settings::ClockType::H12) {
      ampm = (hour >= 12) ? " PM" : " AM";
      int h12 = hour % 12;
      if (h12 == 0) h12 = 12;
      std::snprintf(timeBuf, sizeof(timeBuf), "%d:%02d", h12, minute);
    } else {
      std::snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", hour, minute);
    }
    if (std::strcmp(lv_label_get_text(labelTime), timeBuf) != 0) {
      lv_label_set_text(labelTime, timeBuf);
    }

    currentDate = std::chrono::floor<std::chrono::days>(currentDateTime.Get());
    if (forced || currentDate.IsUpdated()) {
      char dateBuf[24];
      if (gIstOffset && dayDelta == 1) {
        std::snprintf(dateBuf, sizeof(dateBuf), "IST +1D%s", ampm);
      } else if (gIstOffset) {
        std::snprintf(dateBuf,
                      sizeof(dateBuf),
                      "%s %u IST",
                      dateTimeController.DayOfWeekShortToString(),
                      static_cast<unsigned int>(dateTimeController.Day()));
      } else if (ampm[0] != '\0') {
        std::snprintf(dateBuf,
                      sizeof(dateBuf),
                      "%u %s%s",
                      static_cast<unsigned int>(dateTimeController.Day()),
                      dateTimeController.MonthShortToString(),
                      ampm);
      } else {
        std::snprintf(dateBuf,
                      sizeof(dateBuf),
                      "%s %u %s",
                      dateTimeController.DayOfWeekShortToString(),
                      static_cast<unsigned int>(dateTimeController.Day()),
                      dateTimeController.MonthShortToString());
      }
      if (std::strcmp(lv_label_get_text(labelDate), dateBuf) != 0) {
        lv_label_set_text(labelDate, dateBuf);
      }
    }
  }

  heartbeat = heartRateController.HeartRate();
  heartbeatRunning = heartRateController.State() != Controllers::HeartRateController::States::Stopped;
  if (forced || heartbeat.IsUpdated() || heartbeatRunning.IsUpdated()) {
    char hrBuf[16];
    if (heartbeatRunning.Get() && heartbeat.Get() > 0) {
      std::snprintf(hrBuf, sizeof(hrBuf), "HR:%u", static_cast<unsigned int>(heartbeat.Get()));
    } else {
      std::snprintf(hrBuf, sizeof(hrBuf), "HR:--");
    }
    lv_label_set_text(heartbeatValue, hrBuf);
  }

  stepCount = motionController.NbSteps();
  if (forced || stepCount.IsUpdated()) {
    char stepBuf[20];
    std::snprintf(stepBuf, sizeof(stepBuf), "ST:%u", static_cast<unsigned int>(stepCount.Get()));
    lv_label_set_text(stepValue, stepBuf);
    lv_obj_align(stepValue, container, LV_ALIGN_IN_TOP_RIGHT, -14, 114);
  }

  notificationState = notificationManager.AreNewNotificationsAvailable();
  if (forced || notificationState.IsUpdated() || timeTicked) {
    if (gDemoIdx > 0) {
      const DemoCard& card = kDemoCards[(gDemoIdx - 1) % kDemoCount];
      if (std::strcmp(lv_label_get_text(labelPrompt2), card.header) != 0) {
        lv_label_set_text_static(labelPrompt2, card.header);
      }
      if (std::strcmp(lv_label_get_text(notificationIcon), card.body) != 0) {
        lv_label_set_text_static(notificationIcon, card.body);
      }
      lv_obj_set_style_local_text_color(notificationIcon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, text);
    } else if (!notificationManager.IsEmpty()) {
      auto notif = notificationManager.GetLastNotification();
      char cleanTitle[15];
      SanitizeAscii(notif.Title(), cleanTitle, sizeof(cleanTitle));
      char titleLine[18];
      if (cleanTitle[0] != '\0') {
        titleLine[0] = '>';
        titleLine[1] = ' ';
        size_t ti = 0;
        while (cleanTitle[ti] != '\0' && ti + 3 < sizeof(titleLine)) {
          titleLine[ti + 2] = cleanTitle[ti];
          ++ti;
        }
        titleLine[ti + 2] = '\0';
      } else {
        std::snprintf(titleLine, sizeof(titleLine), "> KIROS MSG");
      }

      char cleanMsg[42];
      SanitizeAscii(notif.Message(), cleanMsg, sizeof(cleanMsg));
      const char* displayMsg = (cleanMsg[0] != '\0') ? cleanMsg : "NEW ALERT";

      if (std::strcmp(lv_label_get_text(labelPrompt2), titleLine) != 0) {
        lv_label_set_text(labelPrompt2, titleLine);
      }
      if (std::strcmp(lv_label_get_text(notificationIcon), displayMsg) != 0) {
        lv_label_set_text(notificationIcon, displayMsg);
      }
      lv_obj_set_style_local_text_color(notificationIcon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, text);
    } else {
      if (std::strcmp(lv_label_get_text(labelPrompt2), t.idleHeader) != 0) {
        lv_label_set_text_static(labelPrompt2, t.idleHeader);
      }
      if (std::strcmp(lv_label_get_text(notificationIcon), "PROTO-1 ONLINE\nTAP CARD: DEMO") != 0) {
        lv_label_set_text_static(notificationIcon, "PROTO-1 ONLINE\nTAP CARD: DEMO");
      }
      lv_obj_set_style_local_text_color(notificationIcon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, status);
    }
  }
}
