#include "fuzzy_control.h"
#include "app_state.h"
#include "actuators.h"
#include "time_nvs.h"
#include <math.h>

enum FuzzyErrorSet {
  ERR_DINGIN = 0,
  ERR_NORMAL = 1,
  ERR_PANAS  = 2
};

enum FuzzyDeltaSet {
  DERR_TURUN  = 0,
  DERR_STABIL = 1,
  DERR_NAIK   = 2
};

enum FuzzyLampSet {
  LAMP_MATI          = 0,
  LAMP_REDUP         = 1,
  LAMP_SEDANG        = 2,
  LAMP_TERANG        = 3,
  LAMP_SANGAT_TERANG = 4
};

enum VentDiscreteMode {
  VENT_MODE_TUTUP     = 0,
  VENT_MODE_OKSIGEN   = 1,
  VENT_MODE_SIRKULASI = 2,
  VENT_MODE_DARURAT   = 3
};

static float fuzzyTriangle(float x, float a, float b, float c) {
  if (x <= a || x >= c) return 0.0f;
  if (fabs(x - b) < 0.0001f) return 1.0f;
  if (x < b) return (x - a) / (b - a);
  return (c - x) / (c - b);
}

static float fuzzyLeftShoulder(float x, float a, float b) {
  if (x <= a) return 1.0f;
  if (x >= b) return 0.0f;
  return (b - x) / (b - a);
}

static float fuzzyRightShoulder(float x, float a, float b) {
  if (x <= a) return 0.0f;
  if (x >= b) return 1.0f;
  return (x - a) / (b - a);
}

static float muOutputLamp(int setIdx, float x) {
  switch (setIdx) {
    case LAMP_MATI:          return fuzzyLeftShoulder(x, 0.0f, 10.0f);
    case LAMP_REDUP:         return fuzzyTriangle(x, 5.0f, 25.0f, 45.0f);
    case LAMP_SEDANG:        return fuzzyTriangle(x, 30.0f, 50.0f, 70.0f);
    case LAMP_TERANG:        return fuzzyTriangle(x, 55.0f, 75.0f, 95.0f);
    case LAMP_SANGAT_TERANG: return fuzzyRightShoulder(x, 90.0f, 100.0f);
    default:                 return 0.0f;
  }
}

static float defuzzifyCentroidLamp(const float clipLevel[5]) {
  float num = 0.0f;
  float den = 0.0f;
  for (int x = 0; x <= 100; x++) {
    float xf = (float)x;
    float muAgg = 0.0f;
    for (int k = 0; k < 5; k++) {
      if (clipLevel[k] > 0.0f) {
        float clipped = fminf(clipLevel[k], muOutputLamp(k, xf));
        muAgg = fmaxf(muAgg, clipped);
      }
    }
    num += xf * muAgg;
    den += muAgg;
  }
  return (den > 0.0001f) ? (num / den) : 50.0f;
}

bool isIncubationLockdownPhase() {
  return (state.stage == "lockdown") ||
         (state.incubationStatus == "running" && state.currentDay >= INCUBATION_LOCKDOWN_START);
}

void getActiveHumidityBounds(float& outMin, float& outMax) {
  if (isIncubationLockdownPhase()) {
    outMin = HUMIDITY_LOCKDOWN_MIN;
    outMax = HUMIDITY_LOCKDOWN_MAX;
  } else {
    outMin = HUMIDITY_WARN_MIN;
    outMax = HUMIDITY_WARN_MAX;
  }
}

void evaluateVentilationModes(float e, bool isLockdown) {
  if (state.ventMode != "auto") {
    state.ventFuzzyActive = false;
    return;
  }
  state.ventFuzzyActive = false;

  float T = state.filteredTemperature;
  float H = state.filteredHumidity;

  float humHighOn  = isLockdown ? HUMIDITY_LOCKDOWN_MAX : HUMIDITY_WARN_MAX;
  float humHighOff = humHighOn - 4.0f;
  if (H > humHighOn) {
    state.ventHighHumidityLatched = true;
  } else if (H < humHighOff) {
    state.ventHighHumidityLatched = false;
  }

  int currentMode = constrain(state.ventDiscreteMode, 0, 3);
  int desiredMode = currentMode;

  bool thermalEmergency = (T >= TEMP_SAFE_MAX) || (state.temperature >= TEMP_SAFE_MAX) || (e >= 0.70f);
  bool coldEmergency    = (T <= TEMP_SAFE_MIN) || (state.temperature <= TEMP_SAFE_MIN);

  if (thermalEmergency) {
    desiredMode = VENT_MODE_DARURAT;
  } else if (coldEmergency) {
    desiredMode = isLockdown ? VENT_MODE_OKSIGEN : VENT_MODE_TUTUP;
  } else if (currentMode == VENT_MODE_DARURAT) {
    desiredMode = (e <= 0.45f && T <= TEMP_SAFE_MAX - 0.25f) ? VENT_MODE_SIRKULASI : VENT_MODE_DARURAT;
  } else if (isLockdown) {
    if (e < -0.70f) {
      desiredMode = VENT_MODE_OKSIGEN;
    } else if (currentMode <= VENT_MODE_OKSIGEN && e < -0.40f) {
      desiredMode = VENT_MODE_OKSIGEN;
    } else {
      desiredMode = VENT_MODE_SIRKULASI;
    }
  } else {
    bool needSirkulasi = (e >= 0.30f) || (state.ventHighHumidityLatched && e >= -0.30f);
    bool keepSirkulasi = (e >  0.12f) || (state.ventHighHumidityLatched && e >= -0.35f);
    bool needTutup     = (e <= -0.60f);
    bool keepTutup     = (e <  -0.25f);

    if (needSirkulasi || (currentMode == VENT_MODE_SIRKULASI && keepSirkulasi)) {
      desiredMode = VENT_MODE_SIRKULASI;
    } else if (needTutup || (currentMode == VENT_MODE_TUTUP && keepTutup)) {
      desiredMode = VENT_MODE_TUTUP;
    } else {
      desiredMode = VENT_MODE_OKSIGEN;
    }
  }

  unsigned long nowMs = millis();
  bool bypassDwell = !state.ventModeInitialized ||
                     state.ventForceEvalImmediate ||
                     thermalEmergency ||
                     coldEmergency;

  if (desiredMode != currentMode) {
    if (bypassDwell || (nowMs - state.lastVentModeChangeMs >= VENT_MODE_DWELL_MS)) {
      state.ventDiscreteMode     = desiredMode;
      state.lastVentModeChangeMs = nowMs;
      state.ventModeInitialized  = true;
      applyVentilationOutput(VENT_MODE_ANGLES[desiredMode]);
      Serial.printf("[VENT] Pindah ke Mode %d (%d deg) | e=%.2fC H=%.0f%% Stage=%s\n",
                    desiredMode, VENT_MODE_ANGLES[desiredMode], e, H,
                    isLockdown ? "LOCKDOWN" : "SETTER");
    }
  } else if (!state.ventModeInitialized || state.ventForceEvalImmediate ||
             state.ventAngle != VENT_MODE_ANGLES[currentMode]) {
    state.lastVentModeChangeMs = nowMs;
    state.ventModeInitialized  = true;
    applyVentilationOutput(VENT_MODE_ANGLES[currentMode]);
  }
  state.ventForceEvalImmediate = false;
}

void evaluateFuzzyControl() {
  if (lampTestActive) {
    return;
  }
  float e  = state.filteredTemperature - state.targetTemperature;
  float de = 0.0f;
  if (state.tempHistCount > 1) {
    uint8_t oldestIdx = (state.tempHistCount < TEMP_TREND_SAMPLES)
                        ? 0
                        : (state.tempHistIdx % TEMP_TREND_SAMPLES);
    de = state.filteredTemperature - state.tempHistory[oldestIdx];
  }

  float muError[3];
  muError[ERR_DINGIN] = fuzzyLeftShoulder(e, -0.80f, -0.05f);
  muError[ERR_NORMAL] = fuzzyTriangle(e, -0.35f, 0.0f, 0.35f);
  muError[ERR_PANAS]  = fuzzyRightShoulder(e, 0.05f, 0.80f);

  float muDelta[3];
  muDelta[DERR_TURUN]  = fuzzyLeftShoulder(de, -0.18f, -0.02f);
  muDelta[DERR_STABIL] = fuzzyTriangle(de, -0.10f, 0.0f, 0.10f);
  muDelta[DERR_NAIK]   = fuzzyRightShoulder(de, 0.02f, 0.18f);

  const FuzzyLampSet lampRules[3][3] = {
    { LAMP_SANGAT_TERANG, LAMP_SANGAT_TERANG, LAMP_TERANG },
    { LAMP_TERANG,        LAMP_SEDANG,        LAMP_REDUP },
    { LAMP_REDUP,         LAMP_MATI,          LAMP_MATI }
  };

  float clipLamp[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) {
      float alpha = fminf(muError[i], muDelta[j]);
      if (alpha > 0.0f) {
        FuzzyLampSet outL = lampRules[i][j];
        clipLamp[outL] = fmaxf(clipLamp[outL], alpha);
      }
    }
  }

  float crispLamp = defuzzifyCentroidLamp(clipLamp);

  if (state.lampMode == "auto") {
    state.lampFuzzyActive = true;

    if (state.filteredTemperature >= TEMP_SAFE_MAX || state.temperature >= TEMP_SAFE_MAX) {
      state.lampFloatPct        = 0.0f;
      state.lampSeedOnFirstAuto = false;
      applyLampOutput(0);
    } else if (state.filteredTemperature <= TEMP_SAFE_MIN || state.temperature <= TEMP_SAFE_MIN) {
      state.lampFloatPct        = (float)LAMP_AUTO_MAX_PCT;
      state.lampSeedOnFirstAuto = false;
      applyLampOutput(LAMP_AUTO_MAX_PCT);
    } else {
      if (state.lampSeedOnFirstAuto) {
        state.lampFloatPct        = crispLamp;
        state.lampSeedOnFirstAuto = false;
      }

      if (!state.sensorError && fabs(e) <= 1.20f && fabs(e) >= 0.03f) {
        float prevTarget = crispLamp + state.lampIntegralBias;
        bool windupUp    = (prevTarget >= (float)LAMP_AUTO_MAX_PCT) && (e < 0.0f);
        bool windupDown  = (prevTarget <= 0.0f) && (e > 0.0f);
        if (!windupUp && !windupDown) {
          state.lampIntegralBias = constrain(
            state.lampIntegralBias + (-e * LAMP_ADAPTIVE_KI),
            -LAMP_BIAS_MAX,
            LAMP_BIAS_MAX
          );
        }
      }

      float targetLamp   = constrain(crispLamp + state.lampIntegralBias, 0.0f, (float)LAMP_AUTO_MAX_PCT);
      float maxStep      = (fabs(e) <= 0.45f) ? LAMP_SLEW_FINE_PCT : LAMP_SLEW_COARSE_PCT;
      float deltaLamp    = constrain(targetLamp - state.lampFloatPct, -maxStep, maxStep);
      state.lampFloatPct = constrain(state.lampFloatPct + deltaLamp, 0.0f, (float)LAMP_AUTO_MAX_PCT);
      applyLampOutput((int)roundf(state.lampFloatPct));
    }
  } else {
    state.lampFuzzyActive     = false;
    state.lampFloatPct        = (float)state.lampIntensity;
    state.lampSeedOnFirstAuto = false;
  }

  bool isLockdown = isIncubationLockdownPhase();
  evaluateVentilationModes(e, isLockdown);
}

void updateIncubationCycle() {
  if (state.motorRunning && !stepperTestActive) {
    if (millis() - state.motorTurnStartMs >= (unsigned long)state.motorDurationSeconds * 1000UL) {
      stopTurningCycle(true);
    }
  }

  if (state.incubationStatus != "running") {
    if (state.incubationStatus == "idle") {
      state.currentDay       = 0;
      state.stage            = "";
      state.nextTurningEpoch = 0;
      if (!state.motorRunning) state.turningStatus = "idle";
    } else if (state.incubationStatus == "finished") {
      state.currentDay       = INCUBATION_TOTAL_DAYS;
      state.stage            = "lockdown";
      state.nextTurningEpoch = 0;
      state.turningStatus    = "lockdown";
    }
    return;
  }

  time_t now = getCurrentEpoch();

  // Jika startedAtEpoch dicatat pada jam nyata (NTP/RTC) tetapi saat baru boot jam nyata belum siap,
  // pertahankan hari tersimpan sementara sampai NTP/RTC sinkron agar tidak melompat atau kembali ke H-1.
  if (!state.timeSyncedReal && !state.epochUsesFallback && state.startedAtEpoch > now) {
    state.currentDay = constrain(state.currentDay, 1, INCUBATION_TOTAL_DAYS);
    state.stage      = (state.currentDay >= INCUBATION_LOCKDOWN_START) ? "lockdown" : "turning";
    if (state.stage == "lockdown") {
      state.nextTurningEpoch = 0;
      if (state.motorRunning && !stepperTestActive) stopTurningCycle(false);
      state.turningStatus = "lockdown";
    } else if (!state.motorRunning) {
      state.turningStatus = "idle";
    }
    return;
  }

  if (now >= state.finishAtEpoch && state.finishAtEpoch > 0) {
    state.incubationStatus = "finished";
    state.currentDay       = INCUBATION_TOTAL_DAYS;
    if (state.stage != "lockdown") state.ventForceEvalImmediate = true;
    state.stage            = "lockdown";
    state.nextTurningEpoch = 0;
    if (state.motorRunning && !stepperTestActive) stopTurningCycle(false);
    state.turningStatus = "lockdown";
    saveSettingsToNVS();
    return;
  }

  long elapsedSeconds = max(0L, (long)(now - state.startedAtEpoch));
  int calculatedDay   = constrain((int)(elapsedSeconds / 86400L) + 1, 1, INCUBATION_TOTAL_DAYS);
  bool dayChanged     = (calculatedDay != state.currentDay);
  state.currentDay    = calculatedDay;

  if (state.currentDay >= INCUBATION_LOCKDOWN_START) {
    if (state.stage != "lockdown") state.ventForceEvalImmediate = true;
    state.stage            = "lockdown";
    state.nextTurningEpoch = 0;
    if (state.motorRunning && !stepperTestActive) stopTurningCycle(false);
    state.turningStatus = "lockdown";
  } else {
    state.stage = "turning";
    if (!state.motorRunning) {
      state.turningStatus = "idle";
      if (state.nextTurningEpoch <= 0) {
        time_t baseTime = (state.lastTurnedEpoch > 0 && state.lastTurnedEpoch <= now) ? state.lastTurnedEpoch : now;
        state.nextTurningEpoch = baseTime + (state.motorIntervalMinutes * 60L);
      }
      if (now >= state.nextTurningEpoch) {
        startTurningCycle();
      }
    }
  }

  if (dayChanged) {
    saveSettingsToNVS();
  }
}

void readSensorData() {
  state.prevTemperature = state.temperature;

  if (state.sht30Available) {
    float t = sht30.readTemperature();
    float h = sht30.readHumidity();

    if (!isnan(t) && !isnan(h)) {
      if (!state.sensorFilterSeeded) {
        state.filteredTemperature = t;
        state.filteredHumidity    = h;
        for (int i = 0; i < TEMP_TREND_SAMPLES; i++) {
          state.tempHistory[i] = t;
        }
        state.tempHistCount      = TEMP_TREND_SAMPLES;
        state.tempHistIdx        = 0;
        state.sensorFilterSeeded = true;
      } else {
        state.filteredTemperature += TEMP_EMA_ALPHA * (t - state.filteredTemperature);
        state.filteredHumidity    += HUM_EMA_ALPHA  * (h - state.filteredHumidity);
        state.tempHistory[state.tempHistIdx] = state.filteredTemperature;
        state.tempHistIdx = (state.tempHistIdx + 1) % TEMP_TREND_SAMPLES;
        if (state.tempHistCount < TEMP_TREND_SAMPLES) state.tempHistCount++;
      }

      state.temperature      = roundf(state.filteredTemperature * 10.0f) / 10.0f;
      state.humidity         = roundf(state.filteredHumidity);
      state.sensorFailStreak = 0;
      state.sensorError      = false;
    } else {
      state.sensorFailStreak++;
      if (state.sensorFailStreak >= 3) {
        state.sensorError = true;
      }
    }
  } else {
    if (sht30.begin(I2C_ADDR_SHT30)) {
      state.sht30Available     = true;
      state.sensorFilterSeeded = false;
      float t = sht30.readTemperature();
      float h = sht30.readHumidity();
      if (!isnan(t) && !isnan(h)) {
        state.filteredTemperature = t;
        state.filteredHumidity    = h;
        for (int i = 0; i < TEMP_TREND_SAMPLES; i++) state.tempHistory[i] = t;
        state.tempHistCount      = TEMP_TREND_SAMPLES;
        state.tempHistIdx        = 0;
        state.sensorFilterSeeded = true;
        state.temperature        = roundf(t * 10.0f) / 10.0f;
        state.humidity           = roundf(h);
        state.sensorFailStreak   = 0;
        state.sensorError        = false;
      } else {
        state.sensorFailStreak++;
        if (state.sensorFailStreak >= 3) state.sensorError = true;
      }
    } else {
      state.sensorFailStreak++;
      if (state.sensorFailStreak >= 3) {
        state.sensorError = true;
      }
    }
  }
}
