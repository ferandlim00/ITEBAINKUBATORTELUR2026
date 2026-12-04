#pragma once

#include <Arduino.h>

extern volatile int  acDimmerIntensity;
extern volatile int  zcTickCount;
extern volatile int  dimTargetTick;
extern volatile bool dimmerZCPaused;

void IRAM_ATTR onDimmerTickISR();
void IRAM_ATTR onZeroCrossISR();
void initRobotDynDimmer();
