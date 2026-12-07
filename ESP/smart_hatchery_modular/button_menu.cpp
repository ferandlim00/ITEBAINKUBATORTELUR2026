#include "button_menu.h"
#include "app_state.h"
#include "actuators.h"
#include "fuzzy_control.h"
#include "time_nvs.h"
#include "network_api.h"
#include <WiFi.h>

const unsigned long BTN_HOLD_CONFIRM_MS  = 850UL;
const unsigned long LOCAL_UI_TIMEOUT_MS  = 15000UL;
const unsigned long LOCAL_TOAST_MS       = 1800UL;
const uint8_t       OLED_MENU_COUNT      = 9;
const uint8_t       OLED_TEST_MENU_COUNT = 8;

LocalUiMode   localUiMode       = LOCAL_UI_HOME;
uint8_t       oledMenuCursor    = 0;
uint8_t       testMenuCursor    = 0;
uint8_t       confirmChoiceIdx  = 0;
uint8_t       pendingStartDay   = 1;
uint8_t       dayPickerValue    = 1;
unsigned long localUiLastActMs  = 0;
unsigned long localToastStartMs = 0;
String        toastTitle        = "";
String        toastSubtitle     = "";

// Menu tombol OLED hanya diaktifkan SETELAH koneksi Wi-Fi berhasil (kecuali mode uji offline).
static bool isWifiReadyForButtonControl() {
#if OFFLINE_LOCAL_TEST_MODE
  return true;
#else
  if (wifiUiPhase == WIFI_UI_CONNECTING || wifiUiPhase == WIFI_UI_CONNECTED_ANIM) {
    return false;
  }
  if (WiFi.status() == WL_CONNECTED) {
    state.wifiEverConnected = true;
  }
  return state.wifiEverConnected;
#endif
}

void applyOledContrastSettings() {
  uint8_t contrast = 0xFF;
  if (state.oledBrightness == 0)      contrast = 0x12;
  else if (state.oledBrightness == 1) contrast = 0x7F;
  else                                contrast = 0xFF;

  if (state.oledAvailable) {
    oled.ssd1306_command(SSD1306_SETCONTRAST);
    oled.ssd1306_command(contrast);
  }
  if (state.oled2Available) {
    oled2.ssd1306_command(SSD1306_SETCONTRAST);
    oled2.ssd1306_command(contrast);
  }
}

void showOledToast(const String& title, const String& subtitle) {
  toastTitle        = title;
  toastSubtitle     = subtitle;
  localUiMode       = LOCAL_UI_TOAST;
  localToastStartMs = millis();
  localUiLastActMs  = millis();
}

void startIncubationLocalOrRemote(int startDay) {
  int day                 = constrain(startDay, 1, INCUBATION_TOTAL_DAYS);
  time_t now              = getCurrentEpoch();
  state.epochUsesFallback = !state.timeSyncedReal;
  state.incubationStatus  = "running";
  state.currentDay        = day;
  state.startedAtEpoch    = now - ((time_t)(day - 1) * 86400L);
  state.finishAtEpoch     = state.startedAtEpoch + ((time_t)INCUBATION_TOTAL_DAYS * 86400L);
  state.encoderOk         = true;

  if (day >= INCUBATION_LOCKDOWN_START) {
    if (state.motorRunning) {
      stopTurningCycle(false);
    }
    state.stage            = "lockdown";
    state.turningStatus    = "lockdown";
    state.lastTurnedEpoch  = 0;
    state.nextTurningEpoch = 0;
  } else {
    state.stage            = "turning";
    state.turningStatus    = "idle";
    state.lastTurnedEpoch  = now;
    state.nextTurningEpoch = now + ((time_t)state.motorIntervalMinutes * 60L);
  }

  pendingStartDay              = 1;
  state.ventForceEvalImmediate = true;
  evaluateFuzzyControl();
  saveSettingsToNVS();
  triggerBuzzerCue(BZ_CUE_START);

  char subBuf[24];
  snprintf(subBuf, sizeof(subBuf), "DAY %02d/21 Aktif!", day);
  showOledToast("SIKLUS DIMULAI", String(subBuf));
  Serial.printf("[INKUBASI] Siklus 21 hari DIMULAI dari Hari ke-%d (stage=%s).\n",
                day, state.stage.c_str());
}

void setIncubationDay(int targetDay) {
  int day                 = constrain(targetDay, 1, INCUBATION_TOTAL_DAYS);
  time_t now              = getCurrentEpoch();
  state.epochUsesFallback = !state.timeSyncedReal;
  state.incubationStatus  = "running";
  state.currentDay        = day;
  state.startedAtEpoch    = now - ((time_t)(day - 1) * 86400L);
  state.finishAtEpoch     = state.startedAtEpoch + ((time_t)INCUBATION_TOTAL_DAYS * 86400L);

  if (day >= INCUBATION_LOCKDOWN_START) {
    if (state.motorRunning) {
      stopTurningCycle(false);
    }
    state.stage            = "lockdown";
    state.turningStatus    = "lockdown";
    state.nextTurningEpoch = 0;
  } else {
    state.stage = "turning";
    if (!state.motorRunning) {
      state.turningStatus = "idle";
      time_t baseTurn = (state.lastTurnedEpoch > 0 && state.lastTurnedEpoch <= now)
                        ? state.lastTurnedEpoch
                        : now;
      state.nextTurningEpoch = baseTurn + ((time_t)state.motorIntervalMinutes * 60L);
      if (state.nextTurningEpoch <= now) {
        state.nextTurningEpoch = now + ((time_t)state.motorIntervalMinutes * 60L);
      }
    }
  }

  state.ventForceEvalImmediate = true;
  evaluateFuzzyControl();
  saveSettingsToNVS();
  triggerBuzzerCue(BZ_CUE_CLICK);

  char subBuf[24];
  snprintf(subBuf, sizeof(subBuf), "DAY %02d/21 Aktif!", day);
  showOledToast("HARI DISESUAIKAN", String(subBuf));
  Serial.printf("[INKUBASI] Hari inkubasi disesuaikan ke Hari ke-%d (stage=%s).\n",
                day, state.stage.c_str());
}

void stopIncubationLocalOrRemote() {
  if (state.motorRunning) {
    stopTurningCycle(false);
  }
  state.incubationStatus       = "idle";
  state.currentDay             = 0;
  state.startedAtEpoch         = 0;
  state.finishAtEpoch          = 0;
  state.stage                  = "";
  state.nextTurningEpoch       = 0;
  state.turningStatus          = "idle";
  state.epochUsesFallback      = (state.lastTurnedEpoch > 0 && !state.timeSyncedReal);
  pendingStartDay              = 1;
  state.ventForceEvalImmediate = true;
  evaluateFuzzyControl();
  saveSettingsToNVS();
  triggerBuzzerCue(BZ_CUE_STOP);
  showOledToast("SIKLUS BERHENTI", "Status: SIAGA");
  Serial.println("[INKUBASI] Siklus inkubasi DIHENTIKAN (Idle).");
}

void openConfirmDialog(bool isStartAction) {
  confirmChoiceIdx = 0;
  localUiMode      = isStartAction ? LOCAL_UI_CONFIRM_START : LOCAL_UI_CONFIRM_STOP;
  localUiLastActMs = millis();
}

void executeMenuSelection(uint8_t itemIdx) {
  localUiLastActMs = millis();
  switch (itemIdx) {
    case 0: // 1. Mulai Inkubasi
      if (state.incubationStatus == "running") {
        char sub[24];
        snprintf(sub, sizeof(sub), "Aktif: DAY %02d/21", state.currentDay);
        showOledToast("SUDAH BERJALAN", String(sub));
      } else {
        openConfirmDialog(true);
      }
      break;

    case 1: // 2. Stop Inkubasi
      if (state.incubationStatus == "idle") {
        showOledToast("BELUM BERJALAN", "Status: SIAGA");
      } else {
        openConfirmDialog(false);
      }
      break;

    case 2: // 3. On / Off Alarm
      if (state.buzzerMuted) {
        setBuzzerMuted(false);
        triggerBuzzerCue(BZ_CUE_CLICK);
        showOledToast("ALARM: ON", "Suara Alarm Aktif");
      } else {
        setBuzzerMuted(true);
        showOledToast("ALARM: OFF", "Alarm Dibisukan");
      }
      break;

    case 3: // 4. Cek Status Koneksi
      localUiMode = LOCAL_UI_CONN_STATUS;
      break;

    case 4: // 5. Uji Alat Aktuator
      testMenuCursor = 0;
      localUiMode    = LOCAL_UI_TEST_MENU;
      break;

    case 5: // 6. Atur Hari Inkubasi
      dayPickerValue = (state.incubationStatus == "running")
                       ? (uint8_t)constrain(state.currentDay, 1, INCUBATION_TOTAL_DAYS)
                       : (uint8_t)constrain((int)pendingStartDay, 1, INCUBATION_TOTAL_DAYS);
      localUiMode    = LOCAL_UI_PICK_DAY;
      break;

    case 6: // 7. Kecerahan OLED
      state.oledBrightness = (state.oledBrightness + 1) % 3;
      applyOledContrastSettings();
      saveSettingsToNVS();
      break;

    case 7: // 8. Tukar Posisi Layar 1/2
      state.oledSwapScreens = !state.oledSwapScreens;
      saveSettingsToNVS();
      showOledToast("POSISI LAYAR", state.oledSwapScreens ? "Layar Ditukar" : "Layar Normal");
      break;

    default: // << Tutup Menu
      localUiMode = LOCAL_UI_HOME;
      break;
  }
}

void executeTestMenuSelection(uint8_t itemIdx) {
  localUiLastActMs = millis();
  switch (itemIdx) {
    case 0: // 1. Uji Lampu Dimmer
      startLampHardwareTest();
      showOledToast("UJI LAMPU DIMMER", "20->50->80% Lamp");
      break;

    case 1: // 2. Uji Servo SG90
      startServoHardwareTest();
      showOledToast("UJI SERVO SG90", "Ayun 0-45-90 deg");
      break;

    case 2: // 3. Uji Stepper Pembalik
      if (state.motorRunning) {
        startStepperHardwareTest();
        showOledToast("STEPPER STOP", "Koil 28BYJ OFF");
      } else {
        startStepperHardwareTest();
        showOledToast("UJI STEPPER 5s", "28BYJ-48 Aktif");
      }
      break;

    case 3: // 4. Uji Buzzer Alarm
      triggerBuzzerCue(BZ_CUE_PREVIEW_ROCK);
      if (state.buzzerStyle == 2)      showOledToast("UJI BUZZER", "LP - Numb");
      else if (state.buzzerStyle == 1) showOledToast("UJI BUZZER", "Smoke On Water");
      else                             showOledToast("UJI BUZZER", "We Will Rock U");
      break;

    case 4: // 5. Uji Semua Aktuator
      startAllHardwareTest();
      showOledToast("UJI SEMUA ALAT", "Lmp+SG90+Stp+Bz");
      break;

    case 5: // 6. Cek Sensor & I2C
      refreshHardwareStatus();
      localUiMode = LOCAL_UI_HW_DIAG;
      break;

    case 6: // 7. Ganti Lagu Alarm
      state.buzzerStyle = (state.buzzerStyle + 1) % 3;
      saveSettingsToNVS();
      triggerBuzzerCue(BZ_CUE_CLICK);
      break;

    default:
      localUiMode = LOCAL_UI_MENU;
      break;
  }
}

void handleShortButtonClick() {
  localUiLastActMs = millis();

  if (localUiMode == LOCAL_UI_TOAST) {
    triggerBuzzerCue(BZ_CUE_CLICK);
    localUiMode = LOCAL_UI_HOME;
    return;
  }

  if (!isWifiReadyForButtonControl()) {
    if (wifiUiPhase != WIFI_UI_CONNECTING && wifiUiPhase != WIFI_UI_CONNECTED_ANIM) {
      triggerBuzzerCue(BZ_CUE_CLICK);
      showOledToast("TUNGGU WIFI OK", "Setup: 192.168.4.1");
    }
    return;
  }

  triggerBuzzerCue(BZ_CUE_CLICK);

  if (localUiMode == LOCAL_UI_HOME) {
    oledMenuCursor = (isAlarmConditionActive() && !state.buzzerMuted) ? 2 : 0;
    localUiMode    = LOCAL_UI_MENU;
    return;
  }

  if (localUiMode == LOCAL_UI_MENU) {
    oledMenuCursor = (oledMenuCursor + 1) % OLED_MENU_COUNT;
    return;
  }

  if (localUiMode == LOCAL_UI_CONN_STATUS) {
    localUiMode = LOCAL_UI_MENU;
    return;
  }

  if (localUiMode == LOCAL_UI_TEST_MENU) {
    testMenuCursor = (testMenuCursor + 1) % OLED_TEST_MENU_COUNT;
    return;
  }

  if (localUiMode == LOCAL_UI_HW_DIAG) {
    localUiMode = LOCAL_UI_TEST_MENU;
    return;
  }

  if (localUiMode == LOCAL_UI_PICK_DAY) {
    if (dayPickerValue >= (uint8_t)INCUBATION_TOTAL_DAYS) {
      dayPickerValue = 0;
    } else {
      dayPickerValue++;
    }
    return;
  }

  if (localUiMode == LOCAL_UI_CONFIRM_START || localUiMode == LOCAL_UI_CONFIRM_STOP) {
    confirmChoiceIdx = (confirmChoiceIdx == 0) ? 1 : 0;
    return;
  }
}

void handleLongButtonHold() {
  localUiLastActMs = millis();

  if (!isWifiReadyForButtonControl()) {
    if (wifiUiPhase != WIFI_UI_CONNECTING && wifiUiPhase != WIFI_UI_CONNECTED_ANIM) {
      triggerBuzzerCue(BZ_CUE_CLICK);
      showOledToast("TUNGGU WIFI OK", "Setup: 192.168.4.1");
    }
    return;
  }

  if (localUiMode == LOCAL_UI_HOME) {
    triggerBuzzerCue(BZ_CUE_CLICK);
    oledMenuCursor = (isAlarmConditionActive() && !state.buzzerMuted) ? 2 : 0;
    localUiMode    = LOCAL_UI_MENU;
    return;
  }

  if (localUiMode == LOCAL_UI_MENU) {
    triggerBuzzerCue(BZ_CUE_CLICK);
    executeMenuSelection(oledMenuCursor);
    return;
  }

  if (localUiMode == LOCAL_UI_CONN_STATUS) {
    triggerBuzzerCue(BZ_CUE_CLICK);
#if OFFLINE_LOCAL_TEST_MODE
    showOledToast("MODE OFFLINE", "Wi-Fi Nonaktif");
#else
    if (portalActive) {
      stopWifiPortal();
      showOledToast("HOTSPOT OFF", "Mode WiFi Normal");
    } else {
      startWifiPortal();
      localUiMode = LOCAL_UI_HOME;
    }
#endif
    return;
  }

  if (localUiMode == LOCAL_UI_TEST_MENU) {
    triggerBuzzerCue(BZ_CUE_CLICK);
    executeTestMenuSelection(testMenuCursor);
    return;
  }

  if (localUiMode == LOCAL_UI_HW_DIAG) {
    triggerBuzzerCue(BZ_CUE_CLICK);
    refreshHardwareStatus();
    return;
  }

  if (localUiMode == LOCAL_UI_PICK_DAY) {
    if (dayPickerValue == 0) {
      triggerBuzzerCue(BZ_CUE_CLICK);
      localUiMode = LOCAL_UI_MENU;
      return;
    }
    if (state.incubationStatus == "running") {
      setIncubationDay((int)dayPickerValue);
    } else {
      pendingStartDay = dayPickerValue;
      triggerBuzzerCue(BZ_CUE_CLICK);
      openConfirmDialog(true);
    }
    return;
  }

  if (localUiMode == LOCAL_UI_CONFIRM_START) {
    if (confirmChoiceIdx == 1) {
      startIncubationLocalOrRemote((int)pendingStartDay);
    } else {
      triggerBuzzerCue(BZ_CUE_CLICK);
      showOledToast("DIBATALKAN", "Belum Dimulai");
    }
    return;
  }

  if (localUiMode == LOCAL_UI_CONFIRM_STOP) {
    if (confirmChoiceIdx == 1) {
      stopIncubationLocalOrRemote();
    } else {
      triggerBuzzerCue(BZ_CUE_CLICK);
      showOledToast("DIBATALKAN", "Tetap Berjalan");
    }
    return;
  }
}

void pollPhysicalSwitches() {
  bool pressed = (digitalRead(PIN_BTN_START) == LOW) || (digitalRead(PIN_BTN_START_ALT) == LOW);
  bool reading = pressed ? LOW : HIGH;
  unsigned long nowMs = millis();

  if (localUiMode == LOCAL_UI_TOAST && (nowMs - localToastStartMs >= LOCAL_TOAST_MS)) {
    localUiMode = LOCAL_UI_HOME;
  } else if (localUiMode != LOCAL_UI_HOME && localUiMode != LOCAL_UI_TOAST &&
             stableBtnState == HIGH && (nowMs - localUiLastActMs >= LOCAL_UI_TIMEOUT_MS)) {
    localUiMode = LOCAL_UI_HOME;
  }

  if (reading != lastBtnReading) {
    lastBtnDebounceMs = nowMs;
  }
  lastBtnReading = reading;

  if (nowMs - lastBtnDebounceMs > 40UL) {
    if (reading != stableBtnState) {
      stableBtnState = reading;
      if (stableBtnState == LOW) {
        btnPressStartMs     = nowMs;
        btnLongPressHandled = false;
        localUiLastActMs    = nowMs;
      } else {
        if (!btnLongPressHandled && (nowMs - btnPressStartMs < BTN_HOLD_CONFIRM_MS)) {
          handleShortButtonClick();
        }
      }
    } else if (stableBtnState == LOW && !btnLongPressHandled) {
      if (nowMs - btnPressStartMs >= BTN_HOLD_CONFIRM_MS) {
        btnLongPressHandled = true;
        handleLongButtonHold();
      }
    }
  }
}
