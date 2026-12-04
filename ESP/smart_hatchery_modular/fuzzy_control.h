#pragma once

#include <Arduino.h>

bool isIncubationLockdownPhase();
void getActiveHumidityBounds(float& outMin, float& outMax);
void evaluateVentilationModes(float e, bool isLockdown);
void evaluateFuzzyControl();
void updateIncubationCycle();
void readSensorData();
