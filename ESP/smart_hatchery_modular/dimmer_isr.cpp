#include "dimmer_isr.h"
#include "config.h"
#include <esp_arduino_version.h>
#include <soc/gpio_struct.h>

hw_timer_t*  dimmerTimer       = NULL;
volatile int acDimmerIntensity = 0;   // 0 - 100 (%)
volatile int zcTickCount       = 0;   // Penghitung tick sejak Zero-Cross terakhir
volatile int dimTargetTick     = 92;  // Tick penyulutan Triac (8 = terang, 92 = redup)
volatile bool dimmerZCPaused   = false;

void IRAM_ATTR onDimmerTickISR() {
  if (dimmerZCPaused) return;

  int pct = acDimmerIntensity;
  if (pct <= 2 || pct >= 98) return;

  int tick = zcTickCount;
  if (tick < 105) {
    tick++;
    zcTickCount = tick;
  }

  int target = dimTargetTick;
  if (tick == target) {
    GPIO.out_w1ts = (1UL << PIN_DIMMER_DIM);
  } else if (tick == target + 2) {
    GPIO.out_w1tc = (1UL << PIN_DIMMER_DIM);
  }
}

void IRAM_ATTR onZeroCrossISR() {
  if (dimmerZCPaused) return;

  zcTickCount = 0;
  int pct = acDimmerIntensity;
  if (pct >= 98) {
    GPIO.out_w1ts = (1UL << PIN_DIMMER_DIM);
  } else {
    GPIO.out_w1tc = (1UL << PIN_DIMMER_DIM);
  }
}

void initRobotDynDimmer() {
  pinMode(PIN_DIMMER_DIM, OUTPUT);
  GPIO.out_w1tc = (1UL << PIN_DIMMER_DIM);
  pinMode(PIN_DIMMER_ZC, INPUT);

#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  dimmerTimer = timerBegin(1000000);
  timerAttachInterrupt(dimmerTimer, &onDimmerTickISR);
  timerAlarm(dimmerTimer, 100, true, 0);
#else
  dimmerTimer = timerBegin(0, 80, true);
  timerAttachInterrupt(dimmerTimer, &onDimmerTickISR, true);
  timerAlarmWrite(dimmerTimer, 100, true);
  timerAlarmEnable(dimmerTimer);
#endif

  attachInterrupt(digitalPinToInterrupt(PIN_DIMMER_ZC), onZeroCrossISR, RISING);
}
