#pragma once
#include "nodo.h"

/*
 * Light sensor. Reads the ambient light and build a representative value
 * between 0.0 and 1.0. Smooth the reading by doing a moving average.
 */
class LDRReader
{
public:
  // The time constant, in ms, controls the input smoothing: the reading
  // follows a change of the light by about 63% after that long. Single reads
  // of the sensor jump over the whole range within seconds (the LEDs flicker
  // and the input picks up noise), so it has to be long.
  // The pin number points to the pin the data line is soldered on.
#ifndef LDR_PIN
#define LDR_PIN 33
#endif
  LDRReader(int pinNumber = LDR_PIN, unsigned long timeConstantMs = 4000, int sensitivity = 1);

  // Must be called from the ino setup and loop.
  void setup();
  void loop();

  // Returns a normalized, dampened value between 0. (no light) and 1. (much lights),
  // adjusted against sensitivity setting.
  float reading();

  // Returns the smoothed value between 0. (no light) and 4095. (much lights),
  // before sensitivity. A single read is meaningless, see above.
  uint16_t readingRaw();

  int sensitivity;

private:
  // Mean of a few reads of the sensor.
  float _sample();

  float _currentLDR;
  unsigned long _timeConstantMs;
  unsigned long _lastSampleMs = 0;
  int _pin;
};
