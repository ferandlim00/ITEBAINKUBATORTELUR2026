#pragma once

#include "config.h"
#include <Wire.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <Adafruit_SHT31.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <RTClib.h>
#include <ESP32Servo.h>

// ============================================================================
// OBJEK PERANGKAT KERAS
// ============================================================================
extern TwoWire           I2C_Dua;
extern Adafruit_SHT31    sht30;
extern Adafruit_SSD1306  oled;
extern Adafruit_SSD1306  oled2;
extern RTC_DS3231        rtc;
extern Servo             sg90Servo;
extern Preferences       prefs;
extern WebServer         portalServer;
extern DNSServer         portalDns;

// ============================================================================
// STATE OPERASIONAL INKUBATOR
// ============================================================================
struct IncubatorState {
  // Status Perangkat I2C
  bool  sht30Available    = false;
  bool  oledAvailable     = false;
  bool  oled2Available    = false;
  bool  rtcAvailable      = false;

  // Sensor & Target
  float temperature         = 37.5f;
  float prevTemperature     = 37.5f;
  float filteredTemperature = 37.5f;
  float filteredHumidity    = 58.0f;
  float tempHistory[TEMP_TREND_SAMPLES] = { 37.5f, 37.5f, 37.5f, 37.5f, 37.5f };
  uint8_t tempHistCount     = 0;
  uint8_t tempHistIdx       = 0;
  bool  sensorFilterSeeded  = false;
  float targetTemperature   = 37.5f;
  float humidity            = 58.0f;
  int   sensorFailStreak    = 0;
  bool  sensorError         = false;

  // Siklus Inkubasi 21 Hari
  String incubationStatus  = "idle";
  int    currentDay        = 0;
  time_t startedAtEpoch    = 0;
  time_t finishAtEpoch     = 0;
  String stage             = "";
  bool   timeSyncedReal    = false;
  bool   epochUsesFallback = false;

  // Lampu Pemanas (RobotDyn AC Dimmer - Bohlam 60W)
  String lampMode            = "auto";
  int    lampIntensity       = 0;
  float  lampFloatPct        = 0.0f;
  float  lampIntegralBias    = 0.0f;
  bool   lampSeedOnFirstAuto = true;
  bool   lampFuzzyActive     = true;

  // Ventilasi (Motor Servo SG90 GPIO 23 - 4 Mode Otomatis Bertahap / Manual)
  String ventMode                = "auto";
  int    ventAngle               = 15;
  int    ventDiscreteMode        = 1;
  bool   ventHighHumidityLatched = false;
  bool   ventForceEvalImmediate  = true;
  bool   ventModeInitialized     = false;
  unsigned long lastVentModeChangeMs = 0;
  bool   ventFuzzyActive         = false;

  // Status Jadwal Pembalikan
  bool          motorRunning          = false;
  bool          encoderOk             = true;
  String        turningStatus         = "idle";
  time_t        lastTurnedEpoch       = 0;
  time_t        nextTurningEpoch      = 0;
  unsigned long motorTurnStartMs      = 0;

  // Parameter Konfigurasi Jadwal Putar
  int motorIntervalMinutes = 120;
  int motorDurationSeconds = 20;
  int motorSpeedPercent    = 50;

  // Kredensial Wi-Fi & Konfigurasi Server Aktif (tersimpan di NVS)
  String wifiSsid          = "";
  String wifiPass          = "";
  String backendUrl        = "";
  String deviceApiKey      = "";

  // Alert Komunikasi
  bool   commAlertPending  = false;
  String commAlertMessage  = "";

  // Pengaturan Buzzer Lagu Rock & Mute + Pengaturan Tampilan OLED
  bool    buzzerMuted      = false;
  uint8_t buzzerStyle      = 2;
  uint8_t oledBrightness   = 2;
  bool    oledSwapScreens  = false;

  // Status Koneksi ke Server Web & Kesiapan Wi-Fi untuk Menu Tombol OLED
  bool   wifiEverConnected = false;
  bool   backendChecked    = false;
  bool   backendConnected  = false;

  // Pelacakan Perintah Terakhir
  long   lastCmdId         = 0;
  String lastCmdTarget     = "";
  String lastCmdAction     = "";
  String lastCmdStatus     = "";
  time_t lastCmdUpdatedAt  = 0;
};

extern IncubatorState state;

// Pertukaran data thread-safe antara Core 1 & Core 0
struct NetExchange {
  SemaphoreHandle_t mutex          = NULL;
  volatile bool     pauseRequested = false;
  volatile bool     inFlight       = false;
  bool              jobPending     = false;
  String            url;
  String            apiKey;
  String            payload;
  bool              resultReady    = false;
  bool              resultConnected = false;
  String            resultBody;
  int               resultCode     = -1;
};

extern NetExchange  netBox;
extern TaskHandle_t netTaskHandle;

enum WifiUiPhase {
  WIFI_UI_NORMAL = 0,
  WIFI_UI_PORTAL,
  WIFI_UI_CONNECTING,
  WIFI_UI_CONNECTED_ANIM,
  WIFI_UI_FAILED_ANIM
};

extern bool          portalActive;
extern bool          portalRoutesRegistered;
extern bool          portalConnecting;
extern bool          portalShutdownPending;
extern unsigned long portalShutdownAtMs;
extern unsigned long wifiConnectStartMs;
extern unsigned long wifiDisconnectedSinceMs;
extern WifiUiPhase   wifiUiPhase;
extern unsigned long wifiAnimStartMs;
extern uint8_t       wifiAnimFrame;
extern String        pendingWifiSsid;
extern String        pendingWifiPass;
extern String        pendingBackendUrl;
extern String        pendingApiKey;
extern String        portalStatusText;
extern String        portalStatusMsg;
extern String        connectedSsidDisplay;
extern String        connectedIpDisplay;

extern unsigned long lastSensorMillis;
extern unsigned long lastTelemetryMillis;
extern unsigned long lastOledMillis;

// Variabel Debounce Push Button Start (GPIO 26)
extern bool          lastBtnReading;
extern bool          stableBtnState;
extern unsigned long lastBtnDebounceMs;
extern unsigned long btnPressStartMs;
extern bool          btnLongPressHandled;

// Variabel Pola Buzzer Non-Blocking (GPIO 19)
extern unsigned long lastBuzzerToggleMs;
extern bool          buzzerPinState;

void   initDefaultStateValues();
void   refreshHardwareStatus();
String getHardwareFaultComponents();
void   buildDeviceCondition(String& outHealth, String& outSummary);
