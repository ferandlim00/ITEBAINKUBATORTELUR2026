#pragma once

#include <Arduino.h>

enum LocalUiMode {
  LOCAL_UI_HOME = 0,
  LOCAL_UI_MENU,
  LOCAL_UI_CONN_STATUS,
  LOCAL_UI_TEST_MENU,
  LOCAL_UI_HW_DIAG,
  LOCAL_UI_PICK_DAY,
  LOCAL_UI_CONFIRM_START,
  LOCAL_UI_CONFIRM_STOP,
  LOCAL_UI_TOAST
};

extern const unsigned long BTN_HOLD_CONFIRM_MS;
extern const unsigned long LOCAL_UI_TIMEOUT_MS;
extern const unsigned long LOCAL_TOAST_MS;
extern const uint8_t       OLED_MENU_COUNT;
extern const uint8_t       OLED_TEST_MENU_COUNT;

extern LocalUiMode   localUiMode;
extern uint8_t       oledMenuCursor;
extern uint8_t       testMenuCursor;
extern uint8_t       confirmChoiceIdx;
extern uint8_t       pendingStartDay;
extern uint8_t       dayPickerValue;
extern unsigned long localUiLastActMs;
extern unsigned long localToastStartMs;
extern String        toastTitle;
extern String        toastSubtitle;

void applyOledContrastSettings();
void showOledToast(const String& title, const String& subtitle);
void startIncubationLocalOrRemote(int startDay = 1);
void setIncubationDay(int targetDay);
void stopIncubationLocalOrRemote();
void openConfirmDialog(bool isStartAction);
void executeMenuSelection(uint8_t itemIdx);
void executeTestMenuSelection(uint8_t itemIdx);
void handleShortButtonClick();
void handleLongButtonHold();
void pollPhysicalSwitches();
