/**
 * UJI ISOLASI SERVO MG90S (GPIO 23) - tanpa Wi-Fi, OLED, dimmer, stepper, buzzer.
 * Setup PWM sama persis dengan firmware utama (ESP32Servo, 50 Hz, 500-2400 us, timer 0).
 *
 * Hasil:
 *   - Servo bergerak di sini tapi diam di firmware utama -> masalah di firmware utama.
 *   - Servo tetap diam di sini -> masalah hardware (servo, kabel, catu daya, GND).
 *
 * Perintah Serial Monitor (115200): ketik sudut 0..180 lalu Enter, atau "s" untuk sapuan otomatis.
 */
#include <ESP32Servo.h>

#define PIN_SERVO 23

Servo servo;
bool sweep = true;

void setup() {
  Serial.begin(115200);
  delay(300);
  ESP32PWM::allocateTimer(0);
  servo.setPeriodHertz(50);
  int ch = servo.attach(PIN_SERVO, 500, 2400);
  Serial.printf("[UJI MG90S] attach GPIO %d -> channel %d (%s)\n", PIN_SERVO, ch, servo.attached() ? "OK" : "GAGAL");
  Serial.println("[UJI MG90S] Ketik 0..180 lalu Enter, atau 's' untuk sapuan otomatis.");
}

void loop() {
  if (Serial.available()) {
    String in = Serial.readStringUntil('\n');
    in.trim();
    if (in == "s") {
      sweep = true;
    } else if (in.length() > 0) {
      sweep = false;
      int a = constrain(in.toInt(), 0, 180);
      servo.write(a);
      Serial.printf("[UJI MG90S] -> %d deg (pulsa %d us)\n", a, servo.readMicroseconds());
    }
  }
  if (sweep) {
    static const int seq[] = { 0, 45, 90, 135, 180, 90 };
    static uint8_t i = 0;
    static unsigned long last = 0;
    if (millis() - last >= 1500) {
      last = millis();
      servo.write(seq[i]);
      Serial.printf("[UJI MG90S] sapuan -> %d deg (pulsa %d us)\n", seq[i], servo.readMicroseconds());
      i = (i + 1) % 6;
    }
  }
}
