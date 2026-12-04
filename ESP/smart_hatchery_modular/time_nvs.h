#pragma once

#include <Arduino.h>
#include <time.h>

time_t getCurrentEpoch();
String formatIso8601Utc(time_t epoch);
void   loadSettingsFromNVS();
void   saveSettingsToNVS();
