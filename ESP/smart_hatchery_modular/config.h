#pragma once

#include <Arduino.h>
#include <IPAddress.h>

// ============================================================================
// 0. MODE OPERASI FIRMWARE (1 = OFFLINE / LOKAL TANPA WI-FI, 0 = ONLINE WI-FI)
// ============================================================================
#define OFFLINE_LOCAL_TEST_MODE  0

// ============================================================================
// 1. DEFINISI PIN GPIO ESP32 DOIT (30-PIN) - SESUAI MAPPING REVISI FINAL
// ============================================================================
#define PIN_I2C2_SDA        16  // RX2 - SDA Bus I2C-2 Khusus OLED-2 (0x3C)
#define PIN_I2C2_SCL        17  // TX2 - SCL Bus I2C-2 Khusus OLED-2 (0x3C)
#define PIN_SERVO_SG90      23  // Signal Motor Servo SG90 (Ventilasi)
#define PIN_STEPPER_IN1     32  // ULN2003 IN1 - Motor Stepper 28BYJ-48 (Pembalik Telur)
#define PIN_STEPPER_IN2     33  // ULN2003 IN2 - Motor Stepper 28BYJ-48 (Pembalik Telur)
#define PIN_STEPPER_IN3     27  // ULN2003 IN3 - Motor Stepper 28BYJ-48 (Pembalik Telur)
#define PIN_STEPPER_IN4     13  // ULN2003 IN4 - Motor Stepper 28BYJ-48 (Pembalik Telur)
#define PIN_BUZZER_SFM27    19  // Positif (+) Buzzer Aktif SFM-27
#define PIN_I2C_SDA         21  // SDA Bus I2C-1 (SHT30, OLED-1, RTC)
#define PIN_I2C_SCL         22  // SCL Bus I2C-1 (SHT30, OLED-1, RTC)
#define PIN_DIMMER_DIM      25  // Output Trigger Gate Triac RobotDyn AC Dimmer
#define PIN_BTN_START       26  // Push Button Start Hardware (INPUT_PULLUP)
#define PIN_BTN_START_ALT   4   // Push Button Start Alternatif/Simulasi (INPUT_PULLUP)
#define PIN_DIMMER_ZC       34  // Input Zero-Cross Detector RobotDyn AC Dimmer

// Konfigurasi Servo SG90 (GPIO 23 via Library ESP32Servo - 50Hz Positional)
#define SERVO_SG90_MIN_US        500
#define SERVO_SG90_MAX_US        2400

// Konfigurasi Motor Stepper 28BYJ-48 + ULN2003 (Half-Step 8 Fase Non-Blocking)
#define STEPPER_HALF_STEP_MIN_US 1200UL  // Kecepatan tertinggi (70%)
#define STEPPER_HALF_STEP_MAX_US 3500UL  // Kecepatan paling halus (10%)

#define BUZZER_LEDC_CHANNEL      4
#define BUZZER_LEDC_BITS         10

// Alamat I2C Perangkat (Agar Tidak Bentrok)
#define I2C_ADDR_SHT30      0x44
#define I2C_ADDR_OLED       0x3C
#define I2C_ADDR_RTC        0x68

// Dimensi Layar OLED 0.96" SSD1306
#define OLED_WIDTH          128
#define OLED_HEIGHT         64
#define OLED_RESET          -1

// ============================================================================
// 2. KONFIGURASI JARINGAN, MQTT, HOTSPOT PORTAL, & IDENTITAS ALAT
// ============================================================================
extern const char* DEVICE_ID;
extern const char* DEFAULT_WIFI_SSID;
extern const char* DEFAULT_WIFI_PASS;

extern const char* AP_HOTSPOT_SSID;
extern const char* AP_HOTSPOT_PASS;
extern const IPAddress AP_LOCAL_IP;
extern const IPAddress AP_GATEWAY_IP;
extern const IPAddress AP_SUBNET_MASK;

extern const char* const BACKEND_DOMAIN_URL;
extern const char* const BACKEND_FALLBACK_URL;
extern const char* const BACKEND_TELEMETRY_URL;
extern const char* const DEVICE_API_KEY;

extern const char* const DEFAULT_BACKEND_URL;
extern const char* const DEFAULT_DEVICE_API_KEY;
extern const char* const MQTT_BROKER_HOST;
extern const uint16_t MQTT_BROKER_PORT;

extern const char* NTP_SERVER_1;
extern const char* NTP_SERVER_2;

// ============================================================================
// 3. BATAS KEAMANAN & KONSTANTA SISTEM (PRD V2.0 & KONTRAK API V2.1)
// ============================================================================
#define TEMP_TREND_SAMPLES        5

extern const float TEMP_SAFE_MIN;
extern const float TEMP_SAFE_MAX;
extern const float TEMP_DEFAULT_TARGET;
extern const float HUMIDITY_WARN_MIN;
extern const float HUMIDITY_WARN_MAX;

extern const int   LAMP_MANUAL_MAX_PCT;
extern const int   LAMP_AUTO_MAX_PCT;
extern const int   VENT_ANGLE_MIN;
extern const int   VENT_ANGLE_MAX;
extern const int   VENT_MODE_ANGLES[4];
extern const float HUMIDITY_WARN_CLEAR_HYST;
extern const float HUMIDITY_LOCKDOWN_MIN;
extern const float HUMIDITY_LOCKDOWN_MAX;

extern const float TEMP_EMA_ALPHA;
extern const float HUM_EMA_ALPHA;
extern const float LAMP_ADAPTIVE_KI;
extern const float LAMP_BIAS_MAX;
extern const float LAMP_SLEW_FINE_PCT;
extern const float LAMP_SLEW_COARSE_PCT;
extern const unsigned long VENT_MODE_DWELL_MS;

extern const int   MOTOR_INTERVAL_MIN;
extern const int   MOTOR_INTERVAL_MAX;
extern const int   MOTOR_DURATION_MIN;
extern const int   MOTOR_DURATION_MAX;
extern const int   MOTOR_SPEED_MIN;
extern const int   MOTOR_SPEED_MAX;

extern const int   INCUBATION_TOTAL_DAYS;
extern const int   INCUBATION_LOCKDOWN_START;

extern const unsigned long TELEMETRY_INTERVAL_MS;
extern const unsigned long SENSOR_READ_INTERVAL_MS;
extern const unsigned long OLED_UPDATE_INTERVAL_MS;
extern const unsigned long OLED_ANIM_INTERVAL_MS;
extern const unsigned long WIFI_CONNECT_TIMEOUT_MS;
extern const unsigned long BOOT_WIFI_TIMEOUT_MS;
extern const unsigned long PORTAL_CONNECT_WAIT_MS;
extern const unsigned long PORTAL_AP_SHUTDOWN_MS;
extern const unsigned long WIFI_ANIM_CONNECTED_MS;
extern const unsigned long WIFI_ANIM_FAILED_MS;
extern const unsigned long WIFI_RECONNECT_FAIL_MS;
