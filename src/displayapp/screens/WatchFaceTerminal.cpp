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
  const lv_color_t kVoidBg = lv_color_hex(0x030508);
  const lv_color_t kCardBg = lv_color_hex(0x0B1017);
  const lv_color_t kFrameBlue = lv_color_hex(0x1E3A5F);
  const lv_color_t kCyan = lv_color_hex(0x38BDF8);
  const lv_color_t kGold = lv_color_hex(0xF59E0B);
  const lv_color_t kEmerald = lv_color_hex(0x10B981);
  const lv_color_t kIceWhite = lv_color_hex(0xF0F9FF);
  const lv_color_t kMuted = lv_color_hex(0x94A3B8);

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
  container = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_pos(container, 0, 0);
  lv_obj_set_size(container, 240, 240);
  lv_obj_set_click(container, false);
  lv_obj_set_style_local_bg_color(container, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, kVoidBg);
  lv_obj_set_style_local_bg_opa(container, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
  lv_obj_set_style_local_border_width(container, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 1);
  lv_obj_set_style_local_border_color(container, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, kFrameBlue);
  lv_obj_set_style_local_radius(container, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 14);

  // Gold tactical corner brackets
  MakeBar(container, 4, 4, 16, 2, kGold);
  MakeBar(container, 4, 4, 2, 16, kGold);
  MakeBar(container, 220, 4, 16, 2, kGold);
  MakeBar(container, 234, 4, 2, 16, kGold);
  MakeBar(container, 4, 234, 16, 2, kGold);
  MakeBar(container, 4, 220, 2, 16, kGold);
  MakeBar(container, 220, 234, 16, 2, kGold);
  MakeBar(container, 234, 220, 2, 16, kGold);

  // Status dot (reuses weather object pointer)
  weather = lv_obj_create(container, nullptr);
  lv_obj_set_pos(weather, 12, 15);
  lv_obj_set_size(weather, 8, 8);
  lv_obj_set_click(weather, false);
  lv_obj_set_style_local_radius(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_RADIUS_CIRCLE);
  lv_obj_set_style_local_border_width(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 0);
  lv_obj_set_style_local_bg_color(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, kCyan);
  lv_obj_set_style_local_bg_opa(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);

  // Top bar: KIROS | BLE/STB | BAT%
  labelPrompt1 = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_color(labelPrompt1, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kCyan);
  lv_obj_set_style_local_text_font(labelPrompt1, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(labelPrompt1, "KIROS");
  lv_obj_set_pos(labelPrompt1, 24, 9);

  connectState = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_color(connectState, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kGold);
  lv_obj_set_style_local_text_font(connectState, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(connectState, "STB");
  lv_obj_set_pos(connectState, 118, 9);

  batteryValue = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_color(batteryValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kEmerald);
  lv_obj_set_style_local_text_font(batteryValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(batteryValue, "--%");
  lv_obj_align(batteryValue, container, LV_ALIGN_IN_TOP_RIGHT, -10, 9);

  MakeBar(container, 10, 34, 220, 2, kCyan);

  // Hero clock (jetbrains_mono_42 supports digits + ':')
  labelTime = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_color(labelTime, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kIceWhite);
  lv_obj_set_style_local_text_font(labelTime, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_42);
  lv_label_set_text_static(labelTime, "00:00");
  lv_obj_align(labelTime, container, LV_ALIGN_IN_TOP_MID, 0, 40);

  labelDate = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_color(labelDate, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kGold);
  lv_obj_set_style_local_text_font(labelDate, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(labelDate, "--- -- ---");
  lv_obj_align(labelDate, container, LV_ALIGN_IN_TOP_MID, 0, 84);

  // Telemetry row
  heartbeatValue = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_color(heartbeatValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kGold);
  lv_obj_set_style_local_text_font(heartbeatValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(heartbeatValue, "HR:--");
  lv_obj_set_pos(heartbeatValue, 12, 110);

  stepValue = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_color(stepValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kCyan);
  lv_obj_set_style_local_text_font(stepValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(stepValue, "ST:0");
  lv_obj_align(stepValue, container, LV_ALIGN_IN_TOP_RIGHT, -12, 110);

  // Live KIROS BLE Chat HUD card
  lv_obj_t* chatBox = lv_obj_create(container, nullptr);
  lv_obj_set_pos(chatBox, 10, 136);
  lv_obj_set_size(chatBox, 220, 92);
  lv_obj_set_click(chatBox, false);
  lv_obj_set_style_local_bg_color(chatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, kCardBg);
  lv_obj_set_style_local_bg_opa(chatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
  lv_obj_set_style_local_border_width(chatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 2);
  lv_obj_set_style_local_border_color(chatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, kCyan);
  lv_obj_set_style_local_radius(chatBox, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 8);

  labelPrompt2 = lv_label_create(container, nullptr);
  lv_obj_set_style_local_text_color(labelPrompt2, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kGold);
  lv_obj_set_style_local_text_font(labelPrompt2, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(labelPrompt2, "> KIROS OS");
  lv_obj_set_pos(labelPrompt2, 18, 142);

  MakeBar(container, 18, 166, 204, 1, kGold);

  notificationIcon = lv_label_create(container, nullptr);
  lv_label_set_long_mode(notificationIcon, LV_LABEL_LONG_BREAK);
  lv_obj_set_width(notificationIcon, 204);
  lv_obj_set_style_local_text_color(notificationIcon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kEmerald);
  lv_obj_set_style_local_text_font(notificationIcon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
  lv_label_set_text_static(notificationIcon, "PROTO-1 ONLINE\nBLE CHAT READY");
  lv_obj_set_pos(notificationIcon, 18, 171);

  taskRefresh = lv_task_create(RefreshTaskCallback, 250, LV_TASK_PRIO_MID, this);
  Refresh();
}

WatchFaceTerminal::~WatchFaceTerminal() {
  lv_task_del(taskRefresh);
  lv_obj_clean(lv_scr_act());
}

void WatchFaceTerminal::Refresh() {
  powerPresent = batteryController.IsPowerPresent();
  batteryPercentRemaining = batteryController.PercentRemaining();
  if (batteryPercentRemaining.IsUpdated() || powerPresent.IsUpdated()) {
    int pct = batteryPercentRemaining.Get();
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    char batBuf[16];
    std::snprintf(batBuf, sizeof(batBuf), "%s%d%%", powerPresent.Get() ? "+" : "", pct);
    lv_label_set_text(batteryValue, batBuf);
    lv_obj_set_style_local_text_color(
      batteryValue, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, pct < 25 ? kGold : kEmerald);
    lv_obj_align(batteryValue, container, LV_ALIGN_IN_TOP_RIGHT, -10, 9);
  }

  bleState = bleController.IsConnected();
  bleRadioEnabled = bleController.IsRadioEnabled();
  if (bleState.IsUpdated() || bleRadioEnabled.IsUpdated()) {
    if (bleState.Get()) {
      lv_label_set_text_static(connectState, "BLE");
      lv_obj_set_style_local_text_color(connectState, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kCyan);
      lv_obj_set_style_local_bg_color(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, kEmerald);
    } else if (bleRadioEnabled.Get()) {
      lv_label_set_text_static(connectState, "STB");
      lv_obj_set_style_local_text_color(connectState, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kGold);
      lv_obj_set_style_local_bg_color(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, kCyan);
    } else {
      lv_label_set_text_static(connectState, "OFF");
      lv_obj_set_style_local_text_color(connectState, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kMuted);
      lv_obj_set_style_local_bg_color(weather, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, kGold);
    }
  }

  currentDateTime = std::chrono::time_point_cast<std::chrono::seconds>(dateTimeController.CurrentDateTime());
  bool timeTicked = currentDateTime.IsUpdated();
  if (timeTicked) {
    uint8_t hour = dateTimeController.Hours();
    uint8_t minute = dateTimeController.Minutes();
    const char* ampm = "";
    char timeBuf[16];
    if (settingsController.GetClockType() == Controllers::Settings::ClockType::H12) {
      if (hour >= 12) {
        ampm = " PM";
      } else {
        ampm = " AM";
      }
      uint8_t h12 = hour % 12;
      if (h12 == 0) h12 = 12;
      std::snprintf(timeBuf, sizeof(timeBuf), "%u:%02u", static_cast<unsigned int>(h12), static_cast<unsigned int>(minute));
    } else {
      std::snprintf(timeBuf, sizeof(timeBuf), "%02u:%02u", static_cast<unsigned int>(hour), static_cast<unsigned int>(minute));
    }
    if (std::strcmp(lv_label_get_text(labelTime), timeBuf) != 0) {
      lv_label_set_text(labelTime, timeBuf);
      lv_obj_align(labelTime, container, LV_ALIGN_IN_TOP_MID, 0, 40);
    }

    currentDate = std::chrono::floor<std::chrono::days>(currentDateTime.Get());
    if (currentDate.IsUpdated()) {
      char dateBuf[32];
      std::snprintf(dateBuf,
                    sizeof(dateBuf),
                    "%s %u %s%s",
                    dateTimeController.DayOfWeekShortToString(),
                    static_cast<unsigned int>(dateTimeController.Day()),
                    dateTimeController.MonthShortToString(),
                    ampm);
      lv_label_set_text(labelDate, dateBuf);
      lv_obj_align(labelDate, container, LV_ALIGN_IN_TOP_MID, 0, 84);
    }
  }

  heartbeat = heartRateController.HeartRate();
  heartbeatRunning = heartRateController.State() != Controllers::HeartRateController::States::Stopped;
  if (heartbeat.IsUpdated() || heartbeatRunning.IsUpdated()) {
    char hrBuf[16];
    if (heartbeatRunning.Get() && heartbeat.Get() > 0) {
      std::snprintf(hrBuf, sizeof(hrBuf), "HR:%u", static_cast<unsigned int>(heartbeat.Get()));
    } else {
      std::snprintf(hrBuf, sizeof(hrBuf), "HR:--");
    }
    lv_label_set_text(heartbeatValue, hrBuf);
  }

  stepCount = motionController.NbSteps();
  if (stepCount.IsUpdated()) {
    char stepBuf[20];
    std::snprintf(stepBuf, sizeof(stepBuf), "ST:%u", static_cast<unsigned int>(stepCount.Get()));
    lv_label_set_text(stepValue, stepBuf);
    lv_obj_align(stepValue, container, LV_ALIGN_IN_TOP_RIGHT, -12, 110);
  }

  notificationState = notificationManager.AreNewNotificationsAvailable();
  if (notificationState.IsUpdated() || timeTicked) {
    if (!notificationManager.IsEmpty()) {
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
        lv_obj_set_style_local_text_color(notificationIcon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kIceWhite);
      }
    } else {
      if (std::strcmp(lv_label_get_text(labelPrompt2), "> KIROS OS") != 0) {
        lv_label_set_text_static(labelPrompt2, "> KIROS OS");
      }
      if (std::strcmp(lv_label_get_text(notificationIcon), "PROTO-1 ONLINE\nBLE CHAT READY") != 0) {
        lv_label_set_text_static(notificationIcon, "PROTO-1 ONLINE\nBLE CHAT READY");
        lv_obj_set_style_local_text_color(notificationIcon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, kEmerald);
      }
    }
  }
}
