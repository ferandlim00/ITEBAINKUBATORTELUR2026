#include "app_state.h"
#include "actuators.h"
#include "button_menu.h"
#include "fuzzy_control.h"
#include <math.h>

// ============================================================================
// KONSTANTA KONFIGURASI JARINGAN & SISTEM
// ============================================================================
const char* DEVICE_ID              = "inkubator-01";
const char* DEFAULT_WIFI_SSID      = "";
const char* DEFAULT_WIFI_PASS      = "";

const char* AP_HOTSPOT_SSID        = "SmartHatchery-Setup";
const char* AP_HOTSPOT_PASS        = "12345678";
const IPAddress AP_LOCAL_IP(192, 168, 4, 1);
const IPAddress AP_GATEWAY_IP(192, 168, 4, 1);
const IPAddress AP_SUBNET_MASK(255, 255, 255, 0);

const char* const BACKEND_DOMAIN_URL     = "https://app.itebaincubatortelur.cc.cd/api/device/telemetry";
const char* const BACKEND_FALLBACK_URL   = "http://192.168.100.4:3000/api/device/telemetry";
const char* const BACKEND_TELEMETRY_URL  = "http://100.102.108.69:3000/api/device/telemetry";
const char* const DEVICE_API_KEY         = "secret-device-token-esp32";

const char* const DEFAULT_BACKEND_URL    = BACKEND_DOMAIN_URL;
const char* const DEFAULT_DEVICE_API_KEY = DEVICE_API_KEY;
const char* const MQTT_BROKER_HOST       = "192.168.100.4";
const uint16_t MQTT_BROKER_PORT          = 1883;

const char* NTP_SERVER_1           = "pool.ntp.org";
const char* NTP_SERVER_2           = "id.pool.ntp.org";

const float TEMP_SAFE_MIN             = 36.5f;
const float TEMP_SAFE_MAX             = 38.5f;
const float TEMP_DEFAULT_TARGET       = 37.5f;
const float HUMIDITY_WARN_MIN         = 45.0f;
const float HUMIDITY_WARN_MAX         = 70.0f;

const int   LAMP_MANUAL_MAX_PCT       = 80;
const int   LAMP_AUTO_MAX_PCT         = 100;
const int   VENT_ANGLE_MIN            = 0;
const int   VENT_ANGLE_MAX            = 90;
const int   VENT_MODE_ANGLES[4]       = { 0, 15, 40, 90 };
const float HUMIDITY_WARN_CLEAR_HYST  = 66.0f;
const float HUMIDITY_LOCKDOWN_MIN     = 60.0f;
const float HUMIDITY_LOCKDOWN_MAX     = 78.0f;

const float TEMP_EMA_ALPHA            = 0.25f;
const float HUM_EMA_ALPHA             = 0.20f;
const float LAMP_ADAPTIVE_KI          = 0.40f;
const float LAMP_BIAS_MAX             = 35.0f;
const float LAMP_SLEW_FINE_PCT        = 1.5f;
const float LAMP_SLEW_COARSE_PCT      = 4.0f;
const unsigned long VENT_MODE_DWELL_MS = 15000UL;

const int   MOTOR_INTERVAL_MIN        = 30;
const int   MOTOR_INTERVAL_MAX        = 480;
const int   MOTOR_DURATION_MIN        = 5;
const int   MOTOR_DURATION_MAX        = 60;
const int   MOTOR_SPEED_MIN           = 10;
const int   MOTOR_SPEED_MAX           = 70;

const int   INCUBATION_TOTAL_DAYS     = 21;
const int   INCUBATION_LOCKDOWN_START = 19;

const unsigned long TELEMETRY_INTERVAL_MS   = 5000UL;
const unsigned long SENSOR_READ_INTERVAL_MS = 2000UL;
const unsigned long OLED_UPDATE_INTERVAL_MS = 1000UL;
const unsigned long OLED_ANIM_INTERVAL_MS   = 250UL;
const unsigned long WIFI_CONNECT_TIMEOUT_MS = 30000UL;
const unsigned long BOOT_WIFI_TIMEOUT_MS    = 15000UL;
const unsigned long PORTAL_CONNECT_WAIT_MS  = 20000UL;
const unsigned long PORTAL_AP_SHUTDOWN_MS   = 5000UL;
const unsigned long WIFI_ANIM_CONNECTED_MS  = 4500UL;
const unsigned long WIFI_ANIM_FAILED_MS     = 3000UL;
const unsigned long WIFI_RECONNECT_FAIL_MS  = 30000UL;

// ============================================================================
// OBJEK PERANGKAT KERAS
// ============================================================================
TwoWire           I2C_Dua = TwoWire(1);
Adafruit_SHT31    sht30   = Adafruit_SHT31();
Adafruit_SSD1306  oled(OLED_WIDTH, OLED_HEIGHT, &Wire, OLED_RESET);
Adafruit_SSD1306  oled2(OLED_WIDTH, OLED_HEIGHT, &I2C_Dua, OLED_RESET);
RTC_DS3231        rtc;
Servo             sg90Servo;
Preferences       prefs;
WebServer         portalServer(80);
DNSServer         portalDns;

// ============================================================================
// STATE GLOBAL
// ============================================================================
IncubatorState state;
NetExchange    netBox;
TaskHandle_t   netTaskHandle = NULL;

bool          portalActive            = false;
bool          portalRoutesRegistered  = false;
bool          portalConnecting        = false;
bool          portalShutdownPending   = false;
unsigned long portalShutdownAtMs      = 0;
unsigned long wifiConnectStartMs      = 0;
unsigned long wifiDisconnectedSinceMs = 0;
WifiUiPhase   wifiUiPhase             = WIFI_UI_NORMAL;
unsigned long wifiAnimStartMs         = 0;
uint8_t       wifiAnimFrame           = 0;
String        pendingWifiSsid         = "";
String        pendingWifiPass         = "";
String        pendingBackendUrl       = "";
String        pendingApiKey           = "";
String        portalStatusText        = "idle";
String        portalStatusMsg         = "";
String        connectedSsidDisplay    = "";
String        connectedIpDisplay      = "";

unsigned long lastSensorMillis    = 0;
unsigned long lastTelemetryMillis = 0;
unsigned long lastOledMillis      = 0;

bool          lastBtnReading      = HIGH;
bool          stableBtnState      = HIGH;
unsigned long lastBtnDebounceMs   = 0;
unsigned long btnPressStartMs     = 0;
bool          btnLongPressHandled = false;

unsigned long lastBuzzerToggleMs  = 0;
bool          buzzerPinState      = false;

void initDefaultStateValues() {
  state.targetTemperature = TEMP_DEFAULT_TARGET;
  state.wifiSsid          = DEFAULT_WIFI_SSID;
  state.wifiPass          = DEFAULT_WIFI_PASS;
  state.backendUrl        = DEFAULT_BACKEND_URL;
  state.deviceApiKey      = DEFAULT_DEVICE_API_KEY;
}

void refreshHardwareStatus() {
  Wire.beginTransmission(I2C_ADDR_RTC);
  bool rtcOkNow = (Wire.endTransmission() == 0);
  if (rtcOkNow && !state.rtcAvailable) {
    rtc.begin(&Wire);
  }
  state.rtcAvailable = rtcOkNow;

  Wire.beginTransmission(I2C_ADDR_OLED);
  bool oled1Ok = (Wire.endTransmission() == 0);
  if (oled1Ok && !state.oledAvailable) {
    state.oledAvailable = oled.begin(SSD1306_SWITCHCAPVCC, I2C_ADDR_OLED);
    if (state.oledAvailable) applyOledContrastSettings();
  } else {
    state.oledAvailable = oled1Ok;
  }

  I2C_Dua.beginTransmission(I2C_ADDR_OLED);
  bool oled2Ok = (I2C_Dua.endTransmission() == 0);
  if (oled2Ok && !state.oled2Available) {
    state.oled2Available = oled2.begin(SSD1306_SWITCHCAPVCC, I2C_ADDR_OLED);
    if (state.oled2Available) applyOledContrastSettings();
  } else {
    state.oled2Available = oled2Ok;
  }
}

String getHardwareFaultComponents() {
  String hwFaults = "";
  auto addHwFault = [&](const char* label) {
    if (!hwFaults.isEmpty()) hwFaults += ", ";
    hwFaults += label;
  };
  if (!state.rtcAvailable) {
    addHwFault("RTC DS3231 (0x68)");
  }
  if (!state.oledAvailable && !state.oled2Available) {
    addHwFault("Kedua Layar OLED (0x3C)");
  }
  if (servoInitializedOnce && !(servoHwReady && sg90Servo.attached())) {
    addHwFault("Servo SG90 PWM (GPIO 23)");
  }
  return hwFaults;
}

void buildDeviceCondition(String& outHealth, String& outSummary) {
  String hwFaults = getHardwareFaultComponents();
  bool hasHwFault = !hwFaults.isEmpty();
  bool tempOut    = !state.sensorError &&
                    (state.temperature > TEMP_SAFE_MAX || state.temperature < TEMP_SAFE_MIN);
  bool motorFault = !state.encoderOk || (state.turningStatus == "fault");
  bool fault      = state.sensorError || tempOut || motorFault || hasHwFault;

  if (fault) {
    outHealth = "fault";
    if (state.sensorError) {
      outSummary = "Gangguan sensor: Pembacaan sensor SHT30/SHT31 gagal 3 kali berturut-turut.";
    } else if (state.temperature > TEMP_SAFE_MAX) {
      outSummary = "Peringatan: Suhu melewati batas atas (" + String(TEMP_SAFE_MAX, 1) + "°C).";
    } else if (state.temperature < TEMP_SAFE_MIN) {
      outSummary = "Peringatan: Suhu di bawah batas bawah (" + String(TEMP_SAFE_MIN, 1) + "°C).";
    } else if (motorFault) {
      outSummary = "Gangguan motor pembalik: Mekanik/stepper pembalik telur tidak merespons normal.";
    } else {
      outSummary = "Gangguan perangkat keras: " + hwFaults + " tidak merespons.";
    }
    return;
  }

  if (state.commAlertPending) {
    outHealth  = "warning";
    outSummary = state.commAlertMessage;
    return;
  }

  float humMinBound, humMaxBound;
  getActiveHumidityBounds(humMinBound, humMaxBound);
  String phaseName = isIncubationLockdownPhase() ? "Fase Lockdown" : "Fase Setter";
  if (!state.sensorError && (state.humidity < humMinBound || state.humidity > humMaxBound)) {
    outHealth = "warning";
    outSummary = (state.humidity < humMinBound)
      ? ("Peringatan: Kelembapan rendah " + String((int)round(state.humidity)) + "% di " + phaseName + " (min " + String((int)humMinBound) + "%).")
      : ("Peringatan: Kelembapan tinggi " + String((int)round(state.humidity)) + "% di " + phaseName + " (maks " + String((int)humMaxBound) + "%).");
    return;
  }

  outHealth = "normal";
  if (state.incubationStatus == "running") {
    String stageLabel = (state.stage == "lockdown") ? "Fase Lockdown" : "Fase Turning";
    outSummary = "Hari ke-" + String(state.currentDay) + " (" + stageLabel + "). Suhu dan aktuator bekerja normal.";
  } else if (state.incubationStatus == "finished") {
    outSummary = "Siklus 21 hari selesai. Alat siap untuk inkubasi berikutnya.";
  } else {
    outSummary = "Inkubator siap (Idle). Suhu dan aktuator bekerja normal.";
  }
}
