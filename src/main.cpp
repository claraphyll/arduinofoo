#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

#define LED_PIN    7
#define NUM_LEDS   30
#define BRIGHTNESS 40   // 0-255, kept low so USB power is enough

Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

void setup() {
  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.show();
}

void loop() {
  // Rainbow spread across the strip, scrolling along over time
  static uint16_t firstHue = 0;
  strip.rainbow(firstHue);
  strip.show();
  firstHue += 256;  // full cycle = 65536, so ~256 steps
  delay(20);
}
