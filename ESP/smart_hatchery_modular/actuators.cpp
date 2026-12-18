#include "actuators.h"
#include "app_state.h"
#include "dimmer_isr.h"
#include "time_nvs.h"
#include <esp_arduino_version.h>
#include <soc/gpio_struct.h>
#include <math.h>
#include <esp_timer.h>

const uint8_t SV_PHASE_IDLE   = 0;

bool          servoHwReady         = false;
bool          servoInitializedOnce = false;
int           lastServoHwAngle     = 0;
float         virtualServoAngle   = 0.0f;
float         targetServoAngle    = 0.0f;
uint8_t       servoMotionPhase    = SV_PHASE_IDLE;

bool          servoTestActive     = false;
unsigned long servoTestStartMs    = 0;
uint8_t       servoTestLastStage  = 255;

bool          lampTestActive      = false;
unsigned long lampTestStartMs     = 0;
uint8_t       lampTestLastStage   = 255;
int           lampTestPct         = 0;
String        lampTestSavedMode   = "auto";
int           lampTestSavedPct    = 0;

bool          stepperTestActive   = false;
unsigned long stepperTestStartMs  = 0;

unsigned long turnCyclePhaseMs    = 0;
bool          turnCycleHolding    = false;
int           turnCycleGoalAngle  = 90;

// --- DRIVER MOTOR STEPPER 28BYJ-48 + ULN2003 (HALF-STEP 8 FASE NON-BLOCKING) ---
const uint8_t STEPPER_SEQ_HALF[8][4] = {
  { 1, 0, 0, 0 },
  { 1, 1, 0, 0 },
  { 0, 1, 0, 0 },
  { 0, 1, 1, 0 },
  { 0, 0, 1, 0 },
  { 0, 0, 1, 1 },
  { 0, 0, 0, 1 },
  { 1, 0, 0, 1 }
};
bool          stepperHwReady       = false;
uint8_t       stepperSeqIdx        = 0;
int8_t        stepperTurnDir       = 1;     // Bergantian +1 (CW) dan -1 (CCW) tiap siklus putar
static esp_timer_handle_t stepperTimer = NULL;
static portMUX_TYPE       stepperMux   = portMUX_INITIALIZER_UNLOCKED;
static volatile bool      stepperTimerOn = false;

void releaseStepperCoils() {
  portENTER_CRITICAL(&stepperMux);
  stepperTimerOn = false;
  digitalWrite(PIN_STEPPER_IN1, LOW);
  digitalWrite(PIN_STEPPER_IN2, LOW);
  digitalWrite(PIN_STEPPER_IN3, LOW);
  digitalWrite(PIN_STEPPER_IN4, LOW);
  portEXIT_CRITICAL(&stepperMux);
  if (stepperTimer != NULL) esp_timer_stop(stepperTimer);
}

void initStepperHardware() {
  pinMode(PIN_STEPPER_IN1, OUTPUT);
  pinMode(PIN_STEPPER_IN2, OUTPUT);
  pinMode(PIN_STEPPER_IN3, OUTPUT);
  pinMode(PIN_STEPPER_IN4, OUTPUT);
  releaseStepperCoils();
  stepperHwReady = true;
  Serial.printf("[STEPPER-28BYJ48] ULN2003 siap pada GPIO IN1=%d, IN2=%d, IN3=%d, IN4=%d\n",
                PIN_STEPPER_IN1, PIN_STEPPER_IN2, PIN_STEPPER_IN3, PIN_STEPPER_IN4);
}

// Dipanggil task esp_timer: laju langkah tetap stabil walau loop() tertahan render OLED/I2C.
static void stepStepperOnce(void* arg) {
  (void)arg;
  portENTER_CRITICAL(&stepperMux);
  if (!stepperTimerOn) {
    portEXIT_CRITICAL(&stepperMux);
    return;
  }
  int8_t dir = stepperTurnDir;
  stepperSeqIdx = (uint8_t)((stepperSeqIdx + (dir >= 0 ? 1 : 7)) % 8);
  digitalWrite(PIN_STEPPER_IN1, STEPPER_SEQ_HALF[stepperSeqIdx][0]);
  digitalWrite(PIN_STEPPER_IN2, STEPPER_SEQ_HALF[stepperSeqIdx][1]);
  digitalWrite(PIN_STEPPER_IN3, STEPPER_SEQ_HALF[stepperSeqIdx][2]);
  digitalWrite(PIN_STEPPER_IN4, STEPPER_SEQ_HALF[stepperSeqIdx][3]);
  portEXIT_CRITICAL(&stepperMux);
}

static void startStepperTimer() {
  if (stepperTimer == NULL) {
    esp_timer_create_args_t args = {};
    args.callback = &stepStepperOnce;
    args.name     = "stepper";
    if (esp_timer_create(&args, &stepperTimer) != ESP_OK) {
      Serial.println("[STEPPER-28BYJ48] Gagal membuat timer langkah.");
      return;
    }
  }
  esp_timer_stop(stepperTimer);
  unsigned long stepDelayUs = stepperTestActive
    ? STEPPER_HALF_STEP_MIN_US
    : (unsigned long)map(
        constrain(state.motorSpeedPercent, MOTOR_SPEED_MIN, MOTOR_SPEED_MAX),
        MOTOR_SPEED_MIN, MOTOR_SPEED_MAX,
        (long)STEPPER_HALF_STEP_MAX_US, (long)STEPPER_HALF_STEP_MIN_US
      );
  stepperTimerOn = true;
  esp_timer_start_periodic(stepperTimer, stepDelayUs);
}

bool initServoHardware() {
  if (sg90Servo.attached()) {
    sg90Servo.detach();
  }
  ESP32PWM::allocateTimer(0);
  sg90Servo.setPeriodHertz(50);
  int ch = sg90Servo.attach(PIN_SERVO_SG90, SERVO_SG90_MIN_US, SERVO_SG90_MAX_US);
  servoHwReady = (ch >= 0) || sg90Servo.attached();
  servoInitializedOnce = true;
  Serial.printf("[SERVO-SG90] ESP32Servo (50Hz, %d-%d us) pada GPIO %d -> %s\n",
                SERVO_SG90_MIN_US, SERVO_SG90_MAX_US, PIN_SERVO_SG90, servoHwReady ? "OK" : "GAGAL");
  return servoHwReady;
}

void commandServoTargetAngle(int angleDeg) {
  if (!servoHwReady || !sg90Servo.attached()) {
    initServoHardware();
  }
  int clamped = constrain(angleDeg, VENT_ANGLE_MIN, VENT_ANGLE_MAX);
  targetServoAngle  = (float)clamped;
  virtualServoAngle = (float)clamped;
  lastServoHwAngle  = clamped;
  sg90Servo.write(clamped);

  Serial.printf("[SERVO-SG90] Posisi -> %d deg (GPIO %d)\n", clamped, PIN_SERVO_SG90);
}

void applyLampOutput(int intensityPercent) {
  int clamped = constrain(intensityPercent, 0, 100);
  if (state.lampMode == "manual") {
    clamped = constrain(clamped, 0, LAMP_MANUAL_MAX_PCT);
  }
  state.lampIntensity = clamped;

  if (clamped <= 2) {
    acDimmerIntensity = 0;
    dimTargetTick     = 92;
    GPIO.out_w1tc     = (1UL << PIN_DIMMER_DIM);
  } else if (clamped >= 98) {
    acDimmerIntensity = 100;
    dimTargetTick     = 8;
    GPIO.out_w1ts     = (1UL << PIN_DIMMER_DIM);
  } else {
    dimTargetTick     = map(clamped, 3, 97, 92, 8);
    acDimmerIntensity = clamped;
  }
}

void applyVentilationOutput(int angleDeg) {
  int clamped = constrain(angleDeg, VENT_ANGLE_MIN, VENT_ANGLE_MAX);
  bool changed = (state.ventAngle != clamped);
  state.ventAngle = clamped;
  if (!servoTestActive) {
    commandServoTargetAngle(clamped);
  }
  if (changed) Serial.printf("[SERVO-SG90] Target Ventilasi -> %d deg (mode=%s)\n", clamped, state.ventMode.c_str());
}

void startServoHardwareTest() {
  servoTestActive    = true;
  servoTestStartMs   = millis();
  servoTestLastStage = 255;
  Serial.println("[SERVO-SG90] Tes gerak dimulai (0 -> 45 -> 90 -> kembali)");
}

void startStepperHardwareTest() {
  if (state.motorRunning) {
    stepperTestActive = false;
    stopTurningCycle(false);
    Serial.println("[STEPPER-28BYJ48] Tes dihentikan (koil OFF).");
    return;
  }
  stepperTestActive  = true;
  stepperTestStartMs = millis();
  startTurningCycle();
  Serial.println("[STEPPER-28BYJ48] Tes putar 5 detik dimulai...");
}

void startLampHardwareTest() {
  if (!lampTestActive) {
    lampTestSavedMode = state.lampMode;
    lampTestSavedPct  = state.lampIntensity;
  }
  lampTestActive    = true;
  lampTestStartMs   = millis();
  lampTestLastStage = 255;
  lampTestPct       = 20;
  Serial.println("[DIMMER] Tes bertahap lampu dimulai (20% -> 50% -> 80% -> kembali)");
}

void startAllHardwareTest() {
  triggerBuzzerCue(BZ_CUE_PREVIEW_ROCK);
  startServoHardwareTest();
  if (!state.motorRunning) {
    stepperTestActive  = true;
    stepperTestStartMs = millis();
    startTurningCycle();
  }
  startLampHardwareTest();
  Serial.println("[ALLTEST] Uji menyeluruh: Buzzer + SG90 + Stepper 28BYJ-48 + Dimmer aktif!");
}

void startTurningCycle() {
  if (!stepperHwReady) initStepperHardware();
  state.motorRunning     = true;
  state.turningStatus    = "turning";
  state.motorTurnStartMs = millis();
  stepperTurnDir         = (stepperTurnDir >= 0) ? -1 : 1; // Bergantian CW <-> CCW tiap siklus
  startStepperTimer();
  Serial.printf("[TURNING] Stepper 28BYJ-48 aktif (%s) selama %d detik (speed %d%%)\n",
                (stepperTurnDir > 0) ? "CW" : "CCW",
                state.motorDurationSeconds, state.motorSpeedPercent);
}

void stopTurningCycle(bool completedNormally) {
  stepperTestActive  = false;
  state.motorRunning = false;
  turnCycleHolding   = false;
  releaseStepperCoils(); // Matikan seluruh koil ULN2003 agar motor tidak panas saat siaga
  commandServoTargetAngle(state.ventAngle); // Pastikan servo SG90 tetap di sudut ventilasi aktif
  if (completedNormally) {
    state.lastTurnedEpoch = getCurrentEpoch();
    if (!state.timeSyncedReal) {
      state.epochUsesFallback = true;
    }
    if (state.incubationStatus == "running" && state.stage == "turning") {
      state.nextTurningEpoch = state.lastTurnedEpoch + (state.motorIntervalMinutes * 60L);
      state.turningStatus    = "idle";
    } else if (state.stage == "lockdown") {
      state.nextTurningEpoch = 0;
      state.turningStatus    = "lockdown";
    } else {
      state.nextTurningEpoch = 0;
      state.turningStatus    = "idle";
    }
    saveSettingsToNVS();
  }
}

void updateServoMotions() {
  unsigned long nowMs = millis();

  // 1. Mode Tes Gerak Servo SG90 dari Menu OLED (0 -> 45 -> 90 -> kembali ke sudut aktif)
  if (servoTestActive) {
    unsigned long el = nowMs - servoTestStartMs;
    if (el < 600UL) {
      if (servoTestLastStage != 0) {
        servoTestLastStage = 0;
        commandServoTargetAngle(0);
      }
    } else if (el < 1200UL) {
      if (servoTestLastStage != 1) {
        servoTestLastStage = 1;
        commandServoTargetAngle(45);
      }
    } else if (el < 1900UL) {
      if (servoTestLastStage != 2) {
        servoTestLastStage = 2;
        commandServoTargetAngle(90);
      }
    } else {
      servoTestActive    = false;
      servoTestLastStage = 255;
      commandServoTargetAngle(state.ventAngle);
      Serial.println("[SERVO-SG90] Tes gerak selesai.");
    }
  }

  // 1b. Mode Tes Bertahap Dimmer Lampu (20% -> 50% -> 80% -> kembali ke mode semula)
  if (lampTestActive) {
    unsigned long el = nowMs - lampTestStartMs;
    if (el < 1200UL) {
      if (lampTestLastStage != 0) {
        lampTestLastStage = 0;
        lampTestPct       = 20;
        applyLampOutput(20);
      }
    } else if (el < 2400UL) {
      if (lampTestLastStage != 1) {
        lampTestLastStage = 1;
        lampTestPct       = 50;
        applyLampOutput(50);
      }
    } else if (el < 3800UL) {
      if (lampTestLastStage != 2) {
        lampTestLastStage = 2;
        lampTestPct       = 80;
        applyLampOutput(80);
      }
    } else {
      lampTestActive    = false;
      lampTestLastStage = 255;
      state.lampMode    = lampTestSavedMode;
      applyLampOutput(lampTestSavedPct);
      state.lampFloatPct = (float)state.lampIntensity;
      Serial.println("[DIMMER] Tes lampu selesai, kembali ke mode semula.");
    }
  }

  // 1c. Hentikan otomatis tes Stepper setelah 5 detik (jika dipicu dari menu tes)
  if (stepperTestActive && state.motorRunning) {
    if (nowMs - stepperTestStartMs >= 5000UL) {
      stepperTestActive = false;
      stopTurningCycle(false);
      Serial.println("[STEPPER-28BYJ48] Tes 5 detik selesai (koil OFF).");
    }
  }

  // 2. Langkah Stepper 28BYJ-48 dijalankan esp_timer (startStepperTimer), bukan dari loop().
}

// --- ENGINE BUZZER LAGU ROCK NON-BLOCKING + FITUR MUTE ---
struct RockStep {
  uint16_t freqHz;
  uint16_t onMs;
  uint16_t offMs;
};

const RockStep ROCK_SONG_BEAT[] = {
  { 196, 150,  90 }, { 196, 150,  90 }, { 392, 340, 360 },
  { 196, 150,  90 }, { 196, 150,  90 }, { 392, 340, 240 },
  { 330, 115,  65 }, { 392, 115,  65 }, { 440, 230, 110 },
  { 330, 115,  65 }, { 392, 115,  65 }, { 466, 120,  55 }, { 440, 300, 520 }
};
const uint8_t ROCK_SONG_BEAT_LEN = sizeof(ROCK_SONG_BEAT) / sizeof(ROCK_SONG_BEAT[0]);

const RockStep ROCK_SONG_TONE[] = {
  { 330, 220,  80 }, { 392, 220,  80 }, { 440, 360, 180 },
  { 330, 220,  80 }, { 392, 220,  80 }, { 466, 170,  60 }, { 440, 360, 180 },
  { 330, 220,  80 }, { 392, 220,  80 }, { 440, 320,  90 }, { 392, 220,  80 }, { 330, 420, 500 }
};
const uint8_t ROCK_SONG_TONE_LEN = sizeof(ROCK_SONG_TONE) / sizeof(ROCK_SONG_TONE[0]);

const RockStep ROCK_SONG_NUMB[] = {
  { 554, 240,  40 }, { 659, 240,  40 }, { 554, 240,  40 },
  { 740, 500,  60 }, { 880, 500,  60 }, { 831, 740, 260 },
  { 554, 240,  40 }, { 659, 240,  40 }, { 554, 240,  40 },
  { 880, 500,  60 }, { 831, 500,  60 }, { 659, 760, 280 },
  { 880, 240,  40 }, { 831, 240,  40 }, { 740, 260,  40 }, { 659, 260,  40 }, { 740, 620, 200 },
  { 740, 240,  40 }, { 831, 240,  40 }, { 880, 260,  40 }, { 659, 280,  40 }, { 554, 700, 520 }
};
const uint8_t ROCK_SONG_NUMB_LEN = sizeof(ROCK_SONG_NUMB) / sizeof(ROCK_SONG_NUMB[0]);

const RockStep CUE_START_RIFF[] = {
  { 330, 95, 45 }, { 392, 95, 45 }, { 440, 95, 45 }, { 587, 280, 80 }
};
const RockStep CUE_STOP_RIFF[] = {
  { 440, 130, 60 }, { 330, 130, 60 }, { 220, 260, 80 }
};
const RockStep CUE_WIFI_RIFF[] = {
  { 392, 85, 50 }, { 523, 160, 60 }
};
const RockStep CUE_CLICK_TICK[] = {
  { 523, 24, 20 }
};

bool          buzzerPwmAttached  = false;
uint8_t       activeBuzzerCue    = BZ_CUE_NONE;
uint8_t       buzzerStepIdx      = 0;
bool          buzzerInOnPhase    = false;
unsigned long buzzerPhaseStartMs = 0;
bool          alarmWasActive     = false;

void buzzerHwOff() {
  if (buzzerPwmAttached) {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    ledcWrite(PIN_BUZZER_SFM27, 0);
    ledcDetach(PIN_BUZZER_SFM27);
#else
    ledcWrite(BUZZER_LEDC_CHANNEL, 0);
    ledcDetachPin(PIN_BUZZER_SFM27);
#endif
    buzzerPwmAttached = false;
    pinMode(PIN_BUZZER_SFM27, OUTPUT);
  }
  digitalWrite(PIN_BUZZER_SFM27, LOW);
  buzzerPinState = false;
}

void buzzerHwOn(uint16_t freqHz, bool useTonePwm) {
  if (useTonePwm && freqHz > 0) {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    if (buzzerPwmAttached) {
      ledcDetach(PIN_BUZZER_SFM27);
    }
    buzzerPwmAttached = ledcAttachChannel(PIN_BUZZER_SFM27, freqHz, BUZZER_LEDC_BITS, BUZZER_LEDC_CHANNEL);
    if (buzzerPwmAttached) {
      ledcWrite(PIN_BUZZER_SFM27, 1UL << (BUZZER_LEDC_BITS - 1));
    } else {
      pinMode(PIN_BUZZER_SFM27, OUTPUT);
      digitalWrite(PIN_BUZZER_SFM27, HIGH);
    }
#else
    ledcSetup(BUZZER_LEDC_CHANNEL, freqHz, BUZZER_LEDC_BITS);
    if (!buzzerPwmAttached) {
      ledcAttachPin(PIN_BUZZER_SFM27, BUZZER_LEDC_CHANNEL);
      buzzerPwmAttached = true;
    }
    ledcWrite(BUZZER_LEDC_CHANNEL, 1UL << (BUZZER_LEDC_BITS - 1));
#endif
  } else {
    if (buzzerPwmAttached) buzzerHwOff();
    digitalWrite(PIN_BUZZER_SFM27, HIGH);
  }
  buzzerPinState = true;
}

void triggerBuzzerCue(uint8_t cue) {
  if (state.buzzerMuted && cue != BZ_CUE_PREVIEW_ROCK) {
    return;
  }
  activeBuzzerCue    = cue;
  buzzerStepIdx      = 0;
  buzzerInOnPhase    = false;
  buzzerPhaseStartMs = 0;
  buzzerHwOff();
}

void setBuzzerMuted(bool muted) {
  state.buzzerMuted = muted;
  if (muted) {
    activeBuzzerCue = BZ_CUE_NONE;
    buzzerHwOff();
  }
  saveSettingsToNVS();
  Serial.printf("[BUZZER] Status Mute -> %s\n", muted ? "AKTIF (SENYAP)" : "BUNYI (ROCK)");
}

bool isAlarmConditionActive() {
  bool isTempAlarm = (state.temperature > TEMP_SAFE_MAX || state.temperature < TEMP_SAFE_MIN);
  return isTempAlarm || state.sensorError;
}

void updateBuzzerAlarm() {
  unsigned long nowMs = millis();
  const RockStep* activeSong = ROCK_SONG_BEAT;
  uint8_t activeSongLen = ROCK_SONG_BEAT_LEN;
  bool useTone = false;
  if (state.buzzerStyle == 2) {
    activeSong    = ROCK_SONG_NUMB;
    activeSongLen = ROCK_SONG_NUMB_LEN;
    useTone       = true;
  } else if (state.buzzerStyle == 1) {
    activeSong    = ROCK_SONG_TONE;
    activeSongLen = ROCK_SONG_TONE_LEN;
    useTone       = true;
  }

  if (activeBuzzerCue != BZ_CUE_NONE) {
    const RockStep* seq = nullptr;
    uint8_t seqLen = 0;
    bool cueTone = useTone;
    switch (activeBuzzerCue) {
      case BZ_CUE_CLICK:        seq = CUE_CLICK_TICK; seqLen = 1; cueTone = false; break;
      case BZ_CUE_START:        seq = CUE_START_RIFF; seqLen = 4; break;
      case BZ_CUE_STOP:         seq = CUE_STOP_RIFF;  seqLen = 3; break;
      case BZ_CUE_WIFI:         seq = CUE_WIFI_RIFF;  seqLen = 2; break;
      case BZ_CUE_PREVIEW_ROCK: seq = activeSong;     seqLen = activeSongLen; break;
      default: break;
    }

    if (seq == nullptr || buzzerStepIdx >= seqLen) {
      activeBuzzerCue = BZ_CUE_NONE;
      buzzerHwOff();
      return;
    }

    if (buzzerPhaseStartMs == 0) {
      buzzerInOnPhase    = true;
      buzzerPhaseStartMs = nowMs;
      buzzerHwOn(seq[buzzerStepIdx].freqHz, cueTone);
      return;
    }

    unsigned long dur = buzzerInOnPhase ? seq[buzzerStepIdx].onMs : seq[buzzerStepIdx].offMs;
    if (nowMs - buzzerPhaseStartMs >= dur) {
      buzzerPhaseStartMs = nowMs;
      if (buzzerInOnPhase) {
        buzzerInOnPhase = false;
        buzzerHwOff();
      } else {
        buzzerStepIdx++;
        if (buzzerStepIdx >= seqLen) {
          activeBuzzerCue = BZ_CUE_NONE;
          buzzerHwOff();
        } else {
          buzzerInOnPhase = true;
          buzzerHwOn(seq[buzzerStepIdx].freqHz, cueTone);
        }
      }
    }
    return;
  }

  bool isCritical = isAlarmConditionActive();
  if (!isCritical || state.buzzerMuted) {
    if (buzzerPinState || buzzerPwmAttached || alarmWasActive) {
      buzzerHwOff();
      alarmWasActive     = false;
      buzzerStepIdx      = 0;
      buzzerInOnPhase    = false;
      buzzerPhaseStartMs = 0;
    }
    return;
  }

  if (!alarmWasActive) {
    alarmWasActive     = true;
    buzzerStepIdx      = 0;
    buzzerInOnPhase    = true;
    buzzerPhaseStartMs = nowMs;
    buzzerHwOn(activeSong[0].freqHz, useTone);
    return;
  }

  unsigned long waitMs = buzzerInOnPhase ? activeSong[buzzerStepIdx].onMs : activeSong[buzzerStepIdx].offMs;
  if (nowMs - buzzerPhaseStartMs >= waitMs) {
    buzzerPhaseStartMs = nowMs;
    if (buzzerInOnPhase) {
      buzzerInOnPhase = false;
      buzzerHwOff();
    } else {
      buzzerStepIdx   = (buzzerStepIdx + 1) % activeSongLen;
      buzzerInOnPhase = true;
      buzzerHwOn(activeSong[buzzerStepIdx].freqHz, useTone);
    }
  }
}
