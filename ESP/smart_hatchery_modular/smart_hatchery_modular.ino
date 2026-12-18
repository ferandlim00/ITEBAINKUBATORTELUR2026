/**
 * ============================================================================
 * SMART HATCHERY MONITORING - FIRMWARE ESP32 DOIT DEVKIT V1 (VERSI MODULAR)
 * ============================================================================
 * Versi modular dari sketch_nov6a.ino agar kompilasi incremental di Arduino IDE
 * atau arduino-cli jauh lebih cepat tanpa mengubah logika maupun kontrak API.
 *
 * Struktur Modul:
 *   - config.h           : Pin GPIO, konstanta hardware, URL, & batas keamanan
 *   - app_state.h/.cpp   : Objek hardware, struct state, & buildDeviceCondition
 *   - dimmer_isr.h/.cpp  : Driver RobotDyn AC Dimmer (Zero-Cross + Tick 100us)
 *   - time_nvs.h/.cpp    : Waktu NTP + RTC DS3231SN & persistensi NVS
 *   - actuators.h/.cpp   : Servo SG90 (Ventilasi) + Stepper 28BYJ-48 ULN2003 (Turning) + Buzzer Rock
 *   - fuzzy_control.h/.cpp: Fuzzy Mamdani, 4-mode ventilasi, siklus 21 hari, SHT30
 *   - oled_ui.h/.cpp     : Bitmap PROGMEM & tampilan Dual OLED SSD1306
 *   - button_menu.h/.cpp : Push button, verifikasi 2 langkah, & menu OLED
 *   - network_api.h/.cpp : Captive Portal Wi-Fi, JSON backend, & task Core 0
 * ============================================================================
 */

#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <esp_system.h>

#include "config.h"
#include "app_state.h"
#include "dimmer_isr.h"
#include "time_nvs.h"
#include "actuators.h"
#include "fuzzy_control.h"
#include "oled_ui.h"
#include "button_menu.h"
#include "network_api.h"
#include "serial_console.h"

static const char* resetReasonLabel(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:  return "POWERON";
    case ESP_RST_EXT:      return "EXT_PIN";
    case ESP_RST_SW:       return "SW_RESET";
    case ESP_RST_PANIC:    return "PANIC";
    case ESP_RST_INT_WDT:  return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT:      return "OTHER_WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    default:               return "OTHER";
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.printf("\n=== SMART HATCHERY ESP32 DOIT (MODULAR) STARTUP (Reset: %s) ===\n",
                resetReasonLabel(esp_reset_reason()));
  Serial.flush();

  initDefaultStateValues();
  loadSettingsFromNVS();

  // 1. Konfigurasi Pin Tombol Start (GPIO 26 & GPIO 4) dan Buzzer
  pinMode(PIN_BTN_START, INPUT_PULLUP);
  pinMode(PIN_BTN_START_ALT, INPUT_PULLUP);
  pinMode(PIN_BUZZER_SFM27, OUTPUT);
  digitalWrite(PIN_BUZZER_SFM27, LOW);

  // 2. Inisialisasi Bus I2C-1 (GPIO 21/22) & Bus I2C-2 (GPIO 16/17)
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  I2C_Dua.begin(PIN_I2C2_SDA, PIN_I2C2_SCL);

  // [A] Sensor SHT30-D / SHT31-D (Alamat 0x44 di I2C-1)
  state.sht30Available = sht30.begin(I2C_ADDR_SHT30);
  Serial.printf("[I2C-1] SHT30  (0x44): %s\n", state.sht30Available ? "OK" : "TIDAK TERDETEKSI");

  // [B1] Layar OLED-1 0.96" SSD1306 (Alamat 0x3C di I2C-1: GPIO 21/22)
  state.oledAvailable = oled.begin(SSD1306_SWITCHCAPVCC, I2C_ADDR_OLED);
  Serial.printf("[I2C-1] OLED-1 (0x3C): %s\n", state.oledAvailable ? "OK" : "TIDAK TERDETEKSI");
  if (state.oledAvailable) {
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);
    oled.setCursor(10, 24);
    oled.println("SMART HATCHERY IoT");
    oled.setCursor(12, 38);
    oled.println("Layar 1: Siap...");
    oled.display();
  }

  // [B2] Layar OLED-2 0.96" SSD1306 (Alamat 0x3C di I2C-2: GPIO 16/17)
  state.oled2Available = oled2.begin(SSD1306_SWITCHCAPVCC, I2C_ADDR_OLED);
  Serial.printf("[I2C-2] OLED-2 (0x3C): %s\n", state.oled2Available ? "OK" : "TIDAK TERDETEKSI");
  if (state.oled2Available) {
    oled2.clearDisplay();
    oled2.setTextSize(1);
    oled2.setTextColor(SSD1306_WHITE);
    oled2.setCursor(10, 24);
    oled2.println("SMART HATCHERY IoT");
    oled2.setCursor(12, 38);
    oled2.println("Layar 2: Siap...");
    oled2.display();
  }

  // [C] Modul Jam RTC DS3231SN (Alamat 0x68 di I2C-1)
  state.rtcAvailable = rtc.begin(&Wire);
  Serial.printf("[I2C-1] RTC    (0x68): %s\n", state.rtcAvailable ? "OK" : "TIDAK TERDETEKSI");

  applyOledContrastSettings();

  // 3. Inisialisasi Stepper 28BYJ-48 ULN2003 (koil OFF = 0 mA saat boot).
  //    Servo SG90 sengaja ditunda hingga setelah inisialisasi Wi-Fi agar lonjakan arus tidak bertabrakan.
  initStepperHardware();
  int savedVentAngle = constrain(state.ventAngle, VENT_ANGLE_MIN, VENT_ANGLE_MAX);
  state.ventAngle    = savedVentAngle;

  // 4. Inisialisasi RobotDyn AC Dimmer (Z-C = GPIO 34, DIM = GPIO 25)
  Serial.println("[TRACE 1] initRobotDynDimmer..."); Serial.flush();
  initRobotDynDimmer();
  Serial.println("[TRACE 2] applyLampOutput..."); Serial.flush();
  applyLampOutput(state.lampIntensity);

  // 5. Baca sensor & perbarui siklus 21 hari sebelum Wi-Fi (tombol OLED baru diaktifkan setelah Wi-Fi terhubung)
  Serial.println("[TRACE 3] readSensorData..."); Serial.flush();
  readSensorData();
  Serial.println("[TRACE 4] updateIncubationCycle..."); Serial.flush();
  updateIncubationCycle();

  // 6. Koneksi Wi-Fi (dinonaktifkan otomatis saat OFFLINE_LOCAL_TEST_MODE == 1)
#if OFFLINE_LOCAL_TEST_MODE
  Serial.println("[MODE OFFLINE] Wi-Fi & server dinonaktifkan (WIFI_OFF) untuk pengujian lokal menyeluruh.");
  WiFi.mode(WIFI_OFF);
  wifiUiPhase            = WIFI_UI_NORMAL;
  state.backendChecked   = false;
  state.backendConnected = false;
#else
  Serial.printf("[TRACE 5] Menyiapkan Wi-Fi (SSID='%s')...\n", state.wifiSsid.c_str()); Serial.flush();
  if (!state.wifiSsid.isEmpty()) {
    Serial.println("[TRACE 6] WiFi.mode(WIFI_STA) + setTxPower(15dBm) + WiFi.begin..."); Serial.flush();
    WiFi.mode(WIFI_STA);
    WiFi.setTxPower(WIFI_POWER_15dBm);
    delay(50);
    WiFi.begin(state.wifiSsid.c_str(), state.wifiPass.c_str());

    wifiUiPhase     = WIFI_UI_CONNECTING;
    wifiAnimStartMs = millis();
    Serial.println("[TRACE 7] updateOledDisplay (connecting)..."); Serial.flush();
    updateOledDisplay();
    Serial.println("[TRACE 8] Menunggu Wi-Fi terhubung..."); Serial.flush();

    unsigned long startWifi    = millis();
    unsigned long lastBootAnim = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startWifi < BOOT_WIFI_TIMEOUT_MS)) {
      updateServoMotions();
      updateBuzzerAlarm();
      if ((servoMotionPhase == SV_PHASE_IDLE) && (millis() - lastBootAnim >= OLED_ANIM_INTERVAL_MS)) {
        lastBootAnim = millis();
        updateOledDisplay();
      }
      delay(5);
    }

    if (WiFi.status() == WL_CONNECTED) {
      state.wifiEverConnected = true;
      connectedSsidDisplay    = state.wifiSsid;
      connectedIpDisplay      = WiFi.localIP().toString();
      Serial.printf("[WIFI] Terhubung ke %s (IP: %s)\n",
                    connectedSsidDisplay.c_str(), connectedIpDisplay.c_str());
      configTime(0, 0, NTP_SERVER_1, NTP_SERVER_2);

      wifiUiPhase     = WIFI_UI_CONNECTED_ANIM;
      wifiAnimStartMs = millis();
      beepWifiConnected();
    } else {
      Serial.println("[WIFI] Gagal tersambung ke Wi-Fi tersimpan, membuka Hotspot Setup...");
      WiFi.disconnect(false);
      startWifiPortal();
    }
  } else {
    Serial.println("[WIFI] Belum ada Wi-Fi di NVS, membuka Hotspot Setup...");
    startWifiPortal();
  }
#endif

  updateOledDisplay();

  // 6.5 Inisialisasi & posisikan Servo SG90 + evaluasi Fuzzy setelah setup jaringan
  delay(100);
  Serial.println("[TRACE 8.5] initServoHardware + evaluateFuzzyControl..."); Serial.flush();
  initServoHardware();
  commandServoTargetAngle(savedVentAngle);
  evaluateFuzzyControl();

#if !OFFLINE_LOCAL_TEST_MODE
  // 7. Jalankan task jaringan HTTP/HTTPS di Core 0
  Serial.println("[TRACE 9] Membuat task TelemetryNet di Core 0..."); Serial.flush();
  netBox.mutex = xSemaphoreCreateMutex();
  if (netBox.mutex != NULL) {
    xTaskCreatePinnedToCore(
      telemetryNetworkTask,
      "TelemetryNet",
      10240,
      NULL,
      1,
      &netTaskHandle,
      0
    );
  }
#endif

  Serial.println("[TRACE 10] Setup selesai, masuk loop()!");
  printSerialConsoleHelp();
  printSystemStatusSerial();
  Serial.flush();
}

void loop() {
  unsigned long nowMs = millis();

  pollSerialConsole();

#if !OFFLINE_LOCAL_TEST_MODE
  handleWifiPortalAndState();
#endif

  pollPhysicalSwitches();
  updateServoMotions();
  updateBuzzerAlarm();

#if !OFFLINE_LOCAL_TEST_MODE
  applyPendingNetworkResult();
#endif

  bool fastUiActive = !stepperTestActive && ((localUiMode != LOCAL_UI_HOME) || (stableBtnState == LOW) || servoTestActive || lampTestActive);
  unsigned long oledInterval = fastUiActive
    ? 60UL
    : ((stepperTestActive || wifiUiPhase != WIFI_UI_NORMAL) ? OLED_ANIM_INTERVAL_MS : OLED_UPDATE_INTERVAL_MS);
  if ((servoMotionPhase == SV_PHASE_IDLE) && (nowMs - lastOledMillis >= oledInterval)) {
    lastOledMillis = nowMs;
    updateOledDisplay();
  }

  if (nowMs - lastSensorMillis >= SENSOR_READ_INTERVAL_MS) {
    lastSensorMillis = nowMs;
    readSensorData();
    updateIncubationCycle();
    evaluateFuzzyControl();
  }

#if !OFFLINE_LOCAL_TEST_MODE
  if (nowMs - lastTelemetryMillis >= TELEMETRY_INTERVAL_MS) {
    lastTelemetryMillis = nowMs;
    sendTelemetryAndPollBackend();
  }
#endif
}
