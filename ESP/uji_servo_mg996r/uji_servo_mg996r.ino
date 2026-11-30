/**
 * ============================================================================
 * SKETCH UJI & KALIBRASI SERVO MG996R 360° (CONTINUOUS) - TIMED STEP + AUTO-STOP
 * ============================================================================
 * Kabel Servo MG996R 360°:
 *   - Oranye / Kuning (Signal) -> GPIO 23 ESP32
 *   - Merah (VCC)              -> +5V Power Supply Eksternal (Min. 2A - 3A)
 *   - Cokelat / Hitam (GND)    -> GND Power Supply DAN WAJIB nyambung ke GND ESP32!
 *
 * Cara Kerja:
 *   Karena MG996R 360° tidak memiliki pembatas sudut internal, sudut 0..90°
 *   dihitung berdasarkan selisih derajat x waktu putar, lalu di-REM (1500 us)
 *   dan dimatikan sinyal PWM-nya (duty = 0) sehingga servo berhenti 100% diam.
 *
 * Cara Uji via Serial Monitor (Baudrate 115200):
 *   - Ketik angka 0 s/d 90 (misal: 45, 90, 0) lalu Enter -> servo bergerak
 *     sesuai selisih sudut lalu langsung BERHENTI.
 *   - Ketik -1 lalu Enter -> kembali ke mode demo otomatis (0 -> 45 -> 90 -> 0).
 * ============================================================================
 */

#include <Arduino.h>
#include <esp_arduino_version.h>

#define PIN_SERVO               23    // Pin Signal Servo MG996R 360°
#define SERVO_360_STOP_US       1500  // Pulsa netral / rem aktif
#define SERVO_360_OPEN_US       1300  // Kecepatan halus arah BUKA (+derajat)
#define SERVO_360_CLOSE_US      1700  // Kecepatan halus arah TUTUP (-derajat)
#define SERVO_360_MS_PER_90DEG  450   // Ubah angka ini untuk kalibrasi 90° (450 ms = 5 ms/derajat)
#define SERVO_360_BRAKE_MS      35    // Durasi rem sebelum PWM dimatikan (duty = 0)
#define SERVO_LEDC_CHANNEL      2
#define SERVO_LEDC_BITS         14

int   currentAngleDeg = 0;
int   manualMode      = 0; // 0 = demo otomatis, 1 = manual via Serial Monitor

void writeServoPulseUs(uint16_t pulseUs) {
  uint32_t duty = 0;
  if (pulseUs > 0) {
    uint32_t maxDuty = (1UL << SERVO_LEDC_BITS) - 1UL;
    duty = (uint32_t)(((uint64_t)pulseUs * maxDuty + 10000ULL) / 20000ULL);
  }
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcWrite(PIN_SERVO, duty);
#else
  ledcWrite(SERVO_LEDC_CHANNEL, duty);
#endif
}

void moveServoToAngle(int targetDeg) {
  int clamped = constrain(targetDeg, 0, 90);
  int diff    = clamped - currentAngleDeg;
  if (diff == 0) {
    writeServoPulseUs(0);
    Serial.printf("[SERVO-360] Sudah di %d deg (diam).\n", clamped);
    return;
  }

  unsigned long moveMs = (unsigned long)((abs(diff) * SERVO_360_MS_PER_90DEG) / 90);
  uint16_t pulse       = (diff > 0) ? SERVO_360_OPEN_US : SERVO_360_CLOSE_US;

  Serial.printf("[SERVO-360] %s: %d -> %d deg (selisih %+d deg, putar %lu ms)...\n",
                (diff > 0) ? "BUKA" : "TUTUP", currentAngleDeg, clamped, diff, moveMs);

  writeServoPulseUs(pulse);
  delay(moveMs);
  writeServoPulseUs(SERVO_360_STOP_US);
  delay(SERVO_360_BRAKE_MS);
  writeServoPulseUs(0); // Putus sinyal PWM agar 100% berhenti diam

  currentAngleDeg = clamped;
  Serial.printf("[SERVO-360] BERHENTI di %d deg.\n", currentAngleDeg);
}

void setup() {
  Serial.begin(115200);
  delay(400);
  Serial.println("\n=== UJI SERVO MG996R 360 (TIMED-STEP AUTO-STOP, GPIO 23) ===");

#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  bool ok = ledcAttachChannel(PIN_SERVO, 50, SERVO_LEDC_BITS, SERVO_LEDC_CHANNEL);
#else
  double f = ledcSetup(SERVO_LEDC_CHANNEL, 50, SERVO_LEDC_BITS);
  ledcAttachPin(PIN_SERVO, SERVO_LEDC_CHANNEL);
  bool ok = (f > 0.0);
#endif
  writeServoPulseUs(0);
  Serial.printf("Inisialisasi PWM 50Hz GPIO %d: %s\n", PIN_SERVO, ok ? "BERHASIL" : "GAGAL");
  Serial.println("Ketik angka 0-90 di Serial Monitor lalu Enter (atau -1 untuk mode demo otomatis).");
}

void checkSerialInput() {
  if (Serial.available() > 0) {
    String input = Serial.readStringUntil('\n');
    input.trim();
    if (input.length() > 0) {
      int val = input.toInt();
      if (val < 0) {
        manualMode = 0;
        Serial.println("-> Kembali ke mode demo otomatis.");
      } else {
        manualMode = 1;
        moveServoToAngle(val);
      }
    }
  }
}

void loop() {
  checkSerialInput();
  if (manualMode) {
    delay(30);
    return;
  }

  const int demoAngles[] = { 45, 90, 45, 0 };
  for (size_t i = 0; i < sizeof(demoAngles) / sizeof(demoAngles[0]); i++) {
    checkSerialInput();
    if (manualMode) return;
    moveServoToAngle(demoAngles[i]);
    delay(1800);
  }
}
