#include <Arduino.h>

#include "LDRReader.h"
#include "logging.h"

// The sensor is sampled this often, in ms, whatever the speed of the loop.
#define LDR_SAMPLE_INTERVAL 20
// Reads averaged into one sample.
#define LDR_OVERSAMPLE 8

LDRReader::LDRReader(int pinNumber, unsigned long timeConstantMs, int sensitivity)
    : sensitivity(sensitivity), _timeConstantMs(timeConstantMs), _pin(pinNumber)
{
  DCHECK(timeConstantMs > 0, "Not enough");
}

float LDRReader::_sample()
{
  uint32_t sum = 0;
  for (int i = 0; i < LDR_OVERSAMPLE; i++)
  {
    sum += analogRead(_pin);
  }
  return sum / (float)LDR_OVERSAMPLE;
}

void LDRReader::setup()
{
  pinMode(_pin, INPUT);
  _currentLDR = _sample(); // Initial value.
  _lastSampleMs = millis();
}

void LDRReader::loop()
{
  unsigned long now = millis();
  unsigned long elapsed = now - _lastSampleMs;
  if (elapsed < LDR_SAMPLE_INTERVAL)
  {
    return;
  }
  _lastSampleMs = now;
  // Exponential moving average over time, so the smoothing does not depend
  // on how fast loop() runs.
  float weight = min(1.0f, elapsed / (float)_timeConstantMs);
  _currentLDR += (_sample() - _currentLDR) * weight;
  DCHECK(_currentLDR <= 4095.0, _currentLDR);
  DCHECK(_currentLDR >= 0.0, _currentLDR);
}

float LDRReader::reading()
{
  if (sensitivity == 0)
  {
    return 0.;
  }
  return min(pow(_currentLDR / 4095.0, 1 / (float)sensitivity), 1.0);
}

uint16_t LDRReader::readingRaw()
{
  return _currentLDR + 0.5f;
}
