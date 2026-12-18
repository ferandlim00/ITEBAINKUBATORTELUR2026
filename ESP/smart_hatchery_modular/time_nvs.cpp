#include "time_nvs.h"
#include "app_state.h"
#include "dimmer_isr.h"
#include <soc/gpio_struct.h>
#include <stdlib.h>

static const time_t FALLBACK_EPOCH_BASE  = 1761460000L;
static const time_t VALID_REAL_EPOCH_MIN = 1700000000L;

static void reconcileFallbackEpochsOnRealSync(time_t newRealNow) {
  if (state.timeSyncedReal) return;
  state.timeSyncedReal = true;

  if (state.epochUsesFallback) {
    time_t oldFallbackNow = FALLBACK_EPOCH_BASE + (time_t)(millis() / 1000UL);
    time_t delta          = newRealNow - oldFallbackNow;

    if (state.startedAtEpoch > 0)   state.startedAtEpoch   += delta;
    if (state.finishAtEpoch > 0)    state.finishAtEpoch    += delta;
    if (state.lastTurnedEpoch > 0)  state.lastTurnedEpoch  += delta;
    if (state.nextTurningEpoch > 0) state.nextTurningEpoch += delta;
    if (state.lastCmdUpdatedAt > 0) state.lastCmdUpdatedAt += delta;

    state.epochUsesFallback = false;
    saveSettingsToNVS();
    Serial.printf("[TIME] Sinkronisasi waktu nyata aktif (%lld)! Menggeser epoch sebesar %+lld detik (Hari ke-%d aman).\n",
                  (long long)newRealNow, (long long)delta, state.currentDay);
  }
}

time_t getCurrentEpoch() {
  time_t now = 0;
  time(&now);
  if (now > VALID_REAL_EPOCH_MIN) {
    reconcileFallbackEpochsOnRealSync(now);
    if (state.rtcAvailable) {
      DateTime rtcNow = rtc.now();
      if (llabs((long long)now - (long long)rtcNow.unixtime()) > 60LL) {
        rtc.adjust(DateTime((uint32_t)now));
      }
    }
    return now;
  }

  if (state.rtcAvailable) {
    DateTime rtcNow = rtc.now();
    if (rtcNow.unixtime() > (uint32_t)VALID_REAL_EPOCH_MIN) {
      time_t rtcEpoch = (time_t)rtcNow.unixtime();
      reconcileFallbackEpochsOnRealSync(rtcEpoch);
      return rtcEpoch;
    }
  }

  return FALLBACK_EPOCH_BASE + (time_t)(millis() / 1000UL);
}

String formatIso8601Utc(time_t epoch) {
  if (epoch <= 0) return "";
  struct tm timeinfo;
  gmtime_r(&epoch, &timeinfo);
  char buf[25];
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
  return String(buf);
}

void loadSettingsFromNVS() {
  prefs.begin("hatchery", true);
  state.wifiSsid             = prefs.getString("wifi_ssid", DEFAULT_WIFI_SSID);
  state.wifiPass             = prefs.getString("wifi_pass", DEFAULT_WIFI_PASS);
  state.backendUrl           = prefs.getString("backend_url", DEFAULT_BACKEND_URL);
  state.deviceApiKey         = prefs.getString("api_key", DEFAULT_DEVICE_API_KEY);
  if (state.backendUrl.isEmpty() ||
      state.backendUrl == "https://itebaincubatortelur.cc.cd/api/device/telemetry" ||
      state.backendUrl == "https://aapanel.itebaincubatortelur.cc.cd/api/device/telemetry" ||
      state.backendUrl == "https://app.itebaincubatortelur.cc.cd/api/device/telemetry" ||
      state.backendUrl == "http://192.168.100.4:3000/api/device/telemetry" ||
      state.backendUrl == "http://100.102.108.69:3000/api/device/telemetry") {
    state.backendUrl = DEFAULT_BACKEND_URL;
  }
  if (state.deviceApiKey.isEmpty()) state.deviceApiKey = DEFAULT_DEVICE_API_KEY;
  state.targetTemperature    = prefs.getFloat("target_temp", TEMP_DEFAULT_TARGET);
  state.motorIntervalMinutes = prefs.getInt("m_interval", 120);
  state.motorDurationSeconds = prefs.getInt("m_duration", 20);
  state.motorSpeedPercent    = prefs.getInt("m_speed", 50);

  state.incubationStatus     = prefs.getString("inc_status", "idle");
  state.currentDay           = prefs.getInt("inc_day", (state.incubationStatus == "running") ? 1 : 0);
  state.startedAtEpoch       = (time_t)prefs.getLong64("inc_start", 0);
  state.finishAtEpoch        = (time_t)prefs.getLong64("inc_finish", 0);
  state.lastTurnedEpoch      = (time_t)prefs.getLong64("last_turn", 0);
  bool hasEpFbKey            = prefs.isKey("ep_fb");
  state.epochUsesFallback    = prefs.getBool("ep_fb", false);
  int64_t savedFbElapsed     = prefs.getLong64("inc_elap", -1);

  state.lampMode             = prefs.getString("lamp_mode", "auto");
  state.lampIntensity        = prefs.getInt("lamp_int", 0);
  state.ventMode             = prefs.getString("vent_mode", "auto");
  state.ventAngle            = prefs.getInt("vent_ang", VENT_MODE_ANGLES[1]);
  state.buzzerMuted          = prefs.getBool("bz_mute", false);
  state.buzzerStyle          = (uint8_t)constrain((int)prefs.getUChar("bz_style", 2), 0, 2);
  state.oledBrightness       = (uint8_t)constrain((int)prefs.getUChar("oled_br", 2), 0, 2);
  state.oledSwapScreens      = prefs.getBool("oled_swap", false);
  prefs.end();

  // Deteksi data NVS lama yang dibuat saat jam masih fallback sebelum key "ep_fb" ada
  if (!hasEpFbKey && state.startedAtEpoch >= FALLBACK_EPOCH_BASE &&
      state.startedAtEpoch < (FALLBACK_EPOCH_BASE + 2592000L)) {
    state.epochUsesFallback = true;
  }

  // Jika sebelumnya dicatat pada jam fallback lalu ESP32 sempat restart saat masih offline,
  // jaga selisih waktu yang sudah ditempuh terhadap basis fallback baru.
  if (state.epochUsesFallback && state.startedAtEpoch > 0 && savedFbElapsed >= 0) {
    time_t fbNow         = FALLBACK_EPOCH_BASE + (time_t)(millis() / 1000UL);
    state.startedAtEpoch = fbNow - (time_t)savedFbElapsed;
    state.finishAtEpoch  = state.startedAtEpoch + ((time_t)INCUBATION_TOTAL_DAYS * 86400L);
    if (state.lastTurnedEpoch > fbNow) {
      state.lastTurnedEpoch = fbNow;
    }
  }

  state.lampFloatPct        = (float)state.lampIntensity;
  state.lampSeedOnFirstAuto = true;
  state.lampFuzzyActive     = (state.lampMode == "auto");
  state.ventFuzzyActive     = false;
  if (state.ventAngle <= 5)       state.ventDiscreteMode = 0;
  else if (state.ventAngle <= 25) state.ventDiscreteMode = 1;
  else if (state.ventAngle <= 65) state.ventDiscreteMode = 2;
  else                            state.ventDiscreteMode = 3;
}

void saveSettingsToNVS() {
  dimmerZCPaused = true;
  GPIO.out_w1tc = (1UL << PIN_DIMMER_DIM);

  int64_t fbElapsed = -1;
  if (state.epochUsesFallback && state.startedAtEpoch > 0) {
    time_t fbNow = FALLBACK_EPOCH_BASE + (time_t)(millis() / 1000UL);
    fbElapsed    = (fbNow > state.startedAtEpoch) ? (int64_t)(fbNow - state.startedAtEpoch) : 0;
  }

  prefs.begin("hatchery", false);
  prefs.putString("wifi_ssid", state.wifiSsid);
  prefs.putString("wifi_pass", state.wifiPass);
  prefs.putString("backend_url", state.backendUrl);
  prefs.putString("api_key", state.deviceApiKey);
  prefs.putFloat("target_temp", state.targetTemperature);
  prefs.putInt("m_interval", state.motorIntervalMinutes);
  prefs.putInt("m_duration", state.motorDurationSeconds);
  prefs.putInt("m_speed", state.motorSpeedPercent);

  prefs.putString("inc_status", state.incubationStatus);
  prefs.putInt("inc_day", state.currentDay);
  prefs.putLong64("inc_start", (int64_t)state.startedAtEpoch);
  prefs.putLong64("inc_finish", (int64_t)state.finishAtEpoch);
  prefs.putLong64("last_turn", (int64_t)state.lastTurnedEpoch);
  prefs.putBool("ep_fb", state.epochUsesFallback);
  prefs.putLong64("inc_elap", fbElapsed);
  prefs.putString("lamp_mode", state.lampMode);
  prefs.putInt("lamp_int", state.lampIntensity);
  prefs.putString("vent_mode", state.ventMode);
  prefs.putInt("vent_ang", state.ventAngle);
  prefs.putBool("bz_mute", state.buzzerMuted);
  prefs.putUChar("bz_style", state.buzzerStyle);
  prefs.putUChar("oled_br", state.oledBrightness);
  prefs.putBool("oled_swap", state.oledSwapScreens);
  prefs.end();

  dimmerZCPaused = false;
}
