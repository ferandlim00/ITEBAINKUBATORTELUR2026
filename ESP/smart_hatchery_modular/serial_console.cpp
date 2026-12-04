#include "serial_console.h"
#include "app_state.h"
#include "actuators.h"
#include "button_menu.h"
#include "fuzzy_control.h"
#include "time_nvs.h"

static bool isDigitsOnly(const String& s) {
  if (s.length() == 0) return false;
  for (size_t i = 0; i < s.length(); i++) {
    if (!isDigit(s[i])) return false;
  }
  return true;
}

void printSerialConsoleHelp() {
  Serial.println("\n--- KONTROL TERMINAL LOKAL (115200 baud) ---");
  Serial.println("  help            : Tampilkan daftar perintah");
  Serial.println("  status          : Tampilkan status sensor, servo, stepper, lampu, buzzer");
  Serial.println("  servo <0-90>    : Set ventilasi MANUAL ke sudut 0..90 deg (SG90 D23)");
  Serial.println("  servo auto      : Kembalikan ventilasi ke mode OTOMATIS (4 mode)");
  Serial.println("  servo test      : Jalankan tes ayun SG90 (0 -> 45 -> 90 -> kembali)");
  Serial.println("  turn            : Putar Stepper 28BYJ-48 sesuai durasi/speed (D32,33,27,13)");
  Serial.println("  turn stop       : Hentikan Stepper 28BYJ-48 segera (koil OFF)");
  Serial.println("  lamp <0-80>     : Set lampu dimmer MANUAL (0..80%)");
  Serial.println("  lamp auto       : Kembalikan lampu ke Fuzzy Auto");
  Serial.println("  buzzer test     : Putar lagu rock buzzer (GPIO 19)");
  Serial.println("  buzzer mute     : Bisukan buzzer");
  Serial.println("  buzzer unmute   : Aktifkan kembali buzzer");
  Serial.println("  start [1-21]    : Mulai siklus inkubasi (default H-1, atau mis. 'start 5')");
  Serial.println("  day <1-21>      : Sesuaikan hari inkubasi saat berjalan (mis. 'day 19')");
  Serial.println("  stop            : Hentikan siklus inkubasi 21 hari");
  Serial.println("  alltest         : Uji berbarengan (Buzzer + SG90 + Stepper + Status)");
  Serial.println("--------------------------------------------");
}

void printSystemStatusSerial() {
  Serial.println("\n=== STATUS SISTEM LOKAL ===");
  Serial.printf("Mode Jaringan : %s\n", OFFLINE_LOCAL_TEST_MODE ? "OFFLINE LOKAL (Wi-Fi OFF)" : "ONLINE WI-FI");
  Serial.printf("Sinkron Waktu : %s (epoch=%lld)\n",
                state.timeSyncedReal ? "REAL (NTP/RTC)" : "FALLBACK LOKAL",
                (long long)getCurrentEpoch());
  Serial.printf("I2C Hardware  : SHT30=%s | OLED1=%s | OLED2=%s | RTC=%s\n",
                state.sht30Available ? "OK" : "ERR",
                state.oledAvailable ? "OK" : "ERR",
                state.oled2Available ? "OK" : "ERR",
                state.rtcAvailable ? "OK" : "ERR");
  Serial.printf("Sensor        : Suhu=%.1f C (Target=%.1f C) | Lembab=%.0f%%\n",
                state.temperature, state.targetTemperature, state.humidity);
  Serial.printf("Inkubasi      : %s (Day=%d/21, Stage=%s)\n",
                state.incubationStatus.c_str(), state.currentDay,
                state.stage.isEmpty() ? "-" : state.stage.c_str());
  Serial.printf("Ventilasi SG90: mode=%s | sudut=%d deg (D%d, attached=%s)\n",
                state.ventMode.c_str(), state.ventAngle, PIN_SERVO_SG90,
                (servoHwReady && sg90Servo.attached()) ? "YA" : "TIDAK");
  Serial.printf("Stepper 28BYJ : running=%s | status=%s | durasi=%ds | speed=%d%% (D%d,D%d,D%d,D%d)\n",
                state.motorRunning ? "YA" : "TIDAK", state.turningStatus.c_str(),
                state.motorDurationSeconds, state.motorSpeedPercent,
                PIN_STEPPER_IN1, PIN_STEPPER_IN2, PIN_STEPPER_IN3, PIN_STEPPER_IN4);
  Serial.printf("Lampu Dimmer  : mode=%s | intensitas=%d%%\n",
                state.lampMode.c_str(), state.lampIntensity);
  Serial.printf("Buzzer        : %s (style=%u)\n",
                state.buzzerMuted ? "MUTE" : "AKTIF", state.buzzerStyle);
  Serial.println("===========================");
}

void pollSerialConsole() {
  if (Serial.available() <= 0) return;

  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;

  String lower = line;
  lower.toLowerCase();

  if (lower == "help" || lower == "?") {
    printSerialConsoleHelp();
    return;
  }

  if (lower == "status" || lower == "s") {
    printSystemStatusSerial();
    return;
  }

  if (lower == "servo auto") {
    state.ventMode               = "auto";
    state.ventFuzzyActive        = false;
    state.ventForceEvalImmediate = true;
    evaluateFuzzyControl();
    saveSettingsToNVS();
    showOledToast("VENTILASI AUTO", "Mode 4-Tahap");
    Serial.printf("[CMD] Ventilasi -> AUTO (%d deg)\n", state.ventAngle);
    return;
  }

  if (lower == "servo test") {
    startServoHardwareTest();
    showOledToast("TES SERVO", "Ayun 0-45-90 deg");
    return;
  }

  if (lower.startsWith("servo ")) {
    String arg = lower.substring(6);
    arg.trim();
    if (isDigitsOnly(arg)) {
      int angle = arg.toInt();
      if (angle >= VENT_ANGLE_MIN && angle <= VENT_ANGLE_MAX) {
        state.ventMode        = "manual";
        state.ventFuzzyActive = false;
        applyVentilationOutput(angle);
        saveSettingsToNVS();
        showOledToast("SERVO MANUAL", String(angle) + " deg");
        Serial.printf("[CMD] Ventilasi -> MANUAL %d deg\n", angle);
      } else {
        Serial.printf("[ERR] Sudut SG90 wajib %d..%d deg.\n", VENT_ANGLE_MIN, VENT_ANGLE_MAX);
      }
    } else {
      Serial.println("[ERR] Format: servo <0-90> | servo auto | servo test");
    }
    return;
  }

  if (lower == "turn") {
    if (state.motorRunning) {
      Serial.println("[INFO] Stepper sudah sedang berputar.");
    } else {
      startTurningCycle();
      showOledToast("TES STEPPER", "Putar 28BYJ-48");
    }
    return;
  }

  if (lower == "turn stop") {
    stopTurningCycle(false);
    showOledToast("STEPPER STOP", "Koil Dimatikan");
    Serial.println("[CMD] Stepper dihentikan & koil OFF.");
    return;
  }

  if (lower == "lamp auto") {
    state.lampMode        = "auto";
    state.lampFuzzyActive = true;
    state.lampFloatPct    = (float)state.lampIntensity;
    evaluateFuzzyControl();
    saveSettingsToNVS();
    Serial.printf("[CMD] Lampu -> AUTO (%d%%)\n", state.lampIntensity);
    return;
  }

  if (lower.startsWith("lamp ")) {
    String arg = lower.substring(5);
    arg.trim();
    if (isDigitsOnly(arg)) {
      int pct = arg.toInt();
      if (pct >= 0 && pct <= LAMP_MANUAL_MAX_PCT) {
        state.lampMode        = "manual";
        state.lampFuzzyActive = false;
        applyLampOutput(pct);
        state.lampFloatPct    = (float)state.lampIntensity;
        saveSettingsToNVS();
        Serial.printf("[CMD] Lampu -> MANUAL %d%%\n", pct);
      } else {
        Serial.printf("[ERR] Intensitas lampu manual wajib 0..%d%%.\n", LAMP_MANUAL_MAX_PCT);
      }
    } else {
      Serial.println("[ERR] Format: lamp <0-80> | lamp auto");
    }
    return;
  }

  if (lower == "buzzer test") {
    triggerBuzzerCue(BZ_CUE_PREVIEW_ROCK);
    showOledToast("TES BUZZER", "Memutar Riff...");
    Serial.println("[CMD] Tes Buzzer Rock aktif.");
    return;
  }

  if (lower == "buzzer mute") {
    setBuzzerMuted(true);
    showOledToast("BUZZER MUTE", "Dibisukan");
    return;
  }

  if (lower == "buzzer unmute") {
    setBuzzerMuted(false);
    triggerBuzzerCue(BZ_CUE_CLICK);
    showOledToast("BUZZER AKTIF", "Siap Bunyi");
    return;
  }

  if (lower == "start" || lower.startsWith("start ")) {
    int startDay = 1;
    if (lower.startsWith("start ")) {
      String arg = lower.substring(6);
      arg.trim();
      if (!isDigitsOnly(arg)) {
        Serial.println("[ERR] Format: start [1-21] (contoh: 'start' atau 'start 5').");
        return;
      }
      startDay = arg.toInt();
      if (startDay < 1 || startDay > INCUBATION_TOTAL_DAYS) {
        Serial.printf("[ERR] Hari awal wajib di rentang 1..%d.\n", INCUBATION_TOTAL_DAYS);
        return;
      }
    }
    if (state.incubationStatus == "running") {
      Serial.printf("[INFO] Siklus sudah berjalan (Day %d/21). Gunakan 'day <1-%d>' untuk mengubah hari.\n",
                    state.currentDay, INCUBATION_TOTAL_DAYS);
    } else {
      startIncubationLocalOrRemote(startDay);
    }
    return;
  }

  if (lower == "day" || lower.startsWith("day ")) {
    if (!lower.startsWith("day ")) {
      Serial.printf("[ERR] Format: day <1-%d> (contoh: 'day 19').\n", INCUBATION_TOTAL_DAYS);
      return;
    }
    String arg = lower.substring(4);
    arg.trim();
    if (!isDigitsOnly(arg)) {
      Serial.printf("[ERR] Format: day <1-%d> (contoh: 'day 19').\n", INCUBATION_TOTAL_DAYS);
      return;
    }
    int targetDay = arg.toInt();
    if (targetDay < 1 || targetDay > INCUBATION_TOTAL_DAYS) {
      Serial.printf("[ERR] Hari inkubasi wajib di rentang 1..%d.\n", INCUBATION_TOTAL_DAYS);
      return;
    }
    if (state.incubationStatus != "running") {
      Serial.printf("[ERR] Siklus belum berjalan. Gunakan 'start %d' untuk memulai dari Hari ke-%d.\n",
                    targetDay, targetDay);
      return;
    }
    setIncubationDay(targetDay);
    return;
  }

  if (lower == "stop") {
    stopIncubationLocalOrRemote();
    return;
  }

  if (lower == "alltest") {
    Serial.println("[ALLTEST] Menguji Buzzer + Servo SG90 + Stepper 28BYJ-48 bersamaan...");
    triggerBuzzerCue(BZ_CUE_CLICK);
    startServoHardwareTest();
    if (!state.motorRunning) {
      startTurningCycle();
    }
    showOledToast("UJI MENYELURUH", "SG90 + Stepper");
    printSystemStatusSerial();
    return;
  }

  Serial.printf("[ERR] Perintah '%s' tidak dikenal. Ketik 'help'.\n", line.c_str());
}
