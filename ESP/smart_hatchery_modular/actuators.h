#pragma once

#include <Arduino.h>

extern const uint8_t SV_PHASE_IDLE;

extern bool          servoHwReady;
extern bool          servoInitializedOnce;
extern int           lastServoHwAngle;
extern float         virtualServoAngle;
extern float         targetServoAngle;
extern uint8_t       servoMotionPhase;
extern bool          servoTestActive;
extern bool          lampTestActive;
extern bool          stepperTestActive;
extern int           lampTestPct;

enum BuzzerCueType {
  BZ_CUE_NONE = 0,
  BZ_CUE_CLICK,
  BZ_CUE_START,
  BZ_CUE_STOP,
  BZ_CUE_WIFI,
  BZ_CUE_PREVIEW_ROCK
};

bool initServoHardware();
void initStepperHardware();
void releaseStepperCoils();
void commandServoTargetAngle(int angleDeg);
void applyLampOutput(int intensityPercent);
void applyVentilationOutput(int angleDeg);
void startServoHardwareTest();
void startStepperHardwareTest();
void startLampHardwareTest();
void startAllHardwareTest();
void startTurningCycle();
void stopTurningCycle(bool completedNormally);
void updateServoMotions();

void buzzerHwOff();
void buzzerHwOn(uint16_t freqHz, bool useTonePwm);
void triggerBuzzerCue(uint8_t cue);
void setBuzzerMuted(bool muted);
bool isAlarmConditionActive();
void updateBuzzerAlarm();
