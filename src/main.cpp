#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

#define LED_PIN    7
#define NUM_LEDS   30
#define BRIGHTNESS 40   // 0-255, kept low so USB power is enough

enum Mode { RAINBOW, PURPLE_WAVE };
const Mode MODE = PURPLE_WAVE;   // pick the animation here

Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

// Rainbow spread across the strip, scrolling along over time
void rainbow() {
  static uint16_t firstHue = 0;
  strip.rainbow(firstHue);
  firstHue += 256;  // full cycle = 65536, so ~256 steps
}

// Background for the purple wave: the bisexual pride flag laid along the
// strip, 2/5 pink, 1/5 purple, 2/5 blue.
struct RGB { uint8_t r, g, b; };
const RGB BI_PINK   = {214,   2, 112};
const RGB BI_PURPLE = {155,  79, 150};
const RGB BI_BLUE   = {  0,  56, 168};

RGB biFlag(uint16_t i) {
  uint16_t fifth = i * 5 / NUM_LEDS;   // which fifth of the strip, 0-4
  if (fifth < 2)  return BI_PINK;
  if (fifth == 2) return BI_PURPLE;
  return BI_BLUE;
}

// Mix a into b by amount (0 = all a, 255 = all b)
uint8_t blend(uint8_t a, uint8_t b, uint8_t amount) {
  return ((uint16_t)a * (255 - amount) + (uint16_t)b * amount) / 255;
}

// A purple pulse travelling along the strip, wrapping from the last LED
// back to the first. Positions are in 1/256ths of an LED for smooth motion.
void purpleWave() {
  const int32_t span      = (int32_t)NUM_LEDS * 256;
  const int32_t halfWidth = 5 * 256;   // wave is ~10 LEDs wide
  const uint16_t speed    = 64;        // 1/4 LED per frame
  static int32_t pos = 0;

  for (uint16_t i = 0; i < NUM_LEDS; i++) {
    // Signed distance from the wave centre, wrapped around the strip
    int32_t d = (int32_t)i * 256 - pos;
    if (d < -span / 2) d += span;
    if (d >= span / 2) d -= span;

    uint8_t level = 0;
    if (abs(d) < halfWidth) {
      uint16_t t = 255 - (uint32_t)abs(d) * 255 / halfWidth;  // linear falloff
      level = t * t / 255;                                     // soften the edges
    }
    // Blend from the flag background to purple at the wave's peak
    RGB bg = biFlag(i);
    strip.setPixelColor(i, strip.gamma32(strip.Color(
        blend(bg.r, 160, level), blend(bg.g, 0, level), blend(bg.b, 255, level))));
  }

  pos = (pos + speed) % span;
}

void setup() {
  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.show();
}

void loop() {
  switch (MODE) {
    case RAINBOW:     rainbow();    break;
    case PURPLE_WAVE: purpleWave(); break;
  }
  strip.show();
  delay(20);
}
