#pragma once

#include <stdint.h>

// A color with 256 steps between two LED levels. At low brightness the LEDs
// only have a few levels left (4 at the lowest setting), so effects and fades
// would move in visible jumps. Showing the two nearest levels in turn, many
// times per second, looks like the levels in between (temporal dithering).
struct FineColor
{
  uint16_t r = 0, g = 0, b = 0; // LED level * 256.

  FineColor() {}
  FineColor(uint16_t red, uint16_t green, uint16_t blue) : r(red), g(green), b(blue) {}

  bool operator==(const FineColor &other) const
  {
    return r == other.r && g == other.g && b == other.b;
  }

  // From this level up one step is under 2% of the light: no need to dither.
  static const uint16_t DITHER_BELOW = 48 * 256;

  // The nearest LED level.
  static uint8_t round(uint16_t value)
  {
    return value >= 255 * 256 ? 255 : (value + 128) >> 8;
  }

  // The value the LEDs show on average.
  static uint16_t shown(uint16_t value)
  {
    return value >= DITHER_BELOW ? round(value) << 8 : value;
  }

  // The LED level to show in one frame. Over 4 frames the levels average to
  // the value. Pixels take turns, so that neighbors do not blink together,
  // and round differently, so that they do not change level together.
  static uint8_t dither(uint16_t value, uint8_t frame, uint16_t pixel)
  {
    static const uint8_t order[4] = {0, 128, 64, 192};
    uint16_t threshold = order[(frame + pixel) & 3] + 8 + 16 * ((pixel >> 2) & 3);
    return (shown(value) + threshold) >> 8;
  }

  // Full saturation, level is the LED level * 256 of the strongest channel.
  static FineColor fromHue(float hue, uint16_t level)
  {
    float position = hue * 6;
    int sector = (int)position;
    uint16_t up = (uint16_t)(level * (position - sector));
    uint16_t down = level - up;
    switch (sector % 6)
    {
    case 0:
      return FineColor(level, up, 0);
    case 1:
      return FineColor(down, level, 0);
    case 2:
      return FineColor(0, level, up);
    case 3:
      return FineColor(0, down, level);
    case 4:
      return FineColor(up, 0, level);
    default:
      return FineColor(level, 0, down);
    }
  }

  static FineColor blend(const FineColor &from, const FineColor &to, float progress)
  {
    auto mix = [progress](uint16_t a, uint16_t b) {
      return (uint16_t)(a + ((float)b - a) * progress + 0.5f);
    };
    return FineColor(mix(from.r, to.r), mix(from.g, to.g), mix(from.b, to.b));
  }

  FineColor scaled(uint32_t numerator, uint32_t denominator) const
  {
    auto scale = [=](uint16_t value) { return (uint16_t)((uint64_t)value * numerator / denominator); };
    return FineColor(scale(r), scale(g), scale(b));
  }
};
