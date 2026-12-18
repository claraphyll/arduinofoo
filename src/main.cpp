#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

#define LED_PIN    7
#define NUM_LEDS   30
#define BRIGHTNESS 40   // 0-255, kept low so USB power is enough

enum Mode { RAINBOW, PURPLE_WAVE, COLOR_TEST };
const Mode MODE = PURPLE_WAVE;   // pick the animation here

Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

// Rainbow spread across the strip, scrolling along over time
void rainbow() {
  static uint16_t firstHue = 0;
  strip.rainbow(firstHue);
  firstHue += 256;  // full cycle = 65536, so ~256 steps
}

// Whole strip solid red, then green, then blue, each channel at full value
// (BRIGHTNESS still applies), one second each. Handy for checking wiring and
// the strip's colour order.
void colorTest() {
  const uint32_t colors[] = {0xFF0000, 0x00FF00, 0x0000FF};
  strip.fill(colors[(millis() / 1000) % 3]);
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

// ---------------------------------------------------------------------------
// Music visualizer, fed over USB serial by host/visualizer.py.
// Protocol: frames of 2 bytes, 0xFF (sync) then the volume level 0-254.
// ---------------------------------------------------------------------------
#define BAUD          115200
#define SYNC_BYTE     0xFF
#define IDLE_TIMEOUT  2000   // ms without frames before falling back to MODE

uint32_t lastFrameMs = 0;
bool     haveFrame   = false;

// Read whatever has arrived; returns true when a complete frame came in.
bool readFrame(uint8_t &level) {
  static bool synced = false;
  bool got = false;
  while (Serial.available()) {
    uint8_t b = Serial.read();
    if (b == SYNC_BYTE)  { synced = true; continue; }
    if (synced)          { level = b; synced = false; got = true; }
  }
  return got;
}

// A bar growing out from the middle of the strip in both directions,
// coloured pink -> purple -> blue the further it reaches, with a peak dot
// on each side that falls back slowly, over a dim bi flag.
void visualize(uint8_t target) {
  const uint8_t half = NUM_LEDS / 2;
  static uint16_t level = 0;   // smoothed level, 0-254 << 4
  static uint16_t peak  = 0;   // peak hold, same scale

  // Fast attack, slow release
  uint16_t t = (uint16_t)target << 4;
  if (t >= level) level = t;
  else           level -= (level - t) / 6 + 1;   // never overshoots below t
  if (level > peak) peak = level;
  else              peak = peak > 40 ? peak - 40 : 0;   // falls the full height in ~1.5s

  // Bar length and peak position in 1/256ths of an LED
  uint32_t len  = (uint32_t)level * half * 256 / (254UL << 4);
  uint16_t peakLed = (uint32_t)peak * half / (254UL << 4);
  if (peakLed >= half) peakLed = half - 1;

  for (uint8_t d = 0; d < half; d++) {         // d = distance from centre
    uint32_t start = (uint32_t)d * 256;
    uint8_t lit = len >= start + 256 ? 255 : (len > start ? len - start : 0);

    // Colour along the bar: pink at the centre, purple, then blue at the ends
    uint8_t pos = (uint16_t)d * 255 / (half - 1);
    RGB c;
    if (pos < 128) c = {blend(BI_PINK.r, BI_PURPLE.r, pos * 2),
                        blend(BI_PINK.g, BI_PURPLE.g, pos * 2),
                        blend(BI_PINK.b, BI_PURPLE.b, pos * 2)};
    else           c = {blend(BI_PURPLE.r, BI_BLUE.r, (pos - 128) * 2),
                        blend(BI_PURPLE.g, BI_BLUE.g, (pos - 128) * 2),
                        blend(BI_PURPLE.b, BI_BLUE.b, (pos - 128) * 2)};

    // Unlit LEDs show a faint version of the same colour
    uint8_t amt = lit > 20 ? lit : 20;
    uint8_t r = (uint16_t)c.r * amt / 255;
    uint8_t g = (uint16_t)c.g * amt / 255;
    uint8_t b = (uint16_t)c.b * amt / 255;
    if (d == peakLed && peak > (16 << 4)) { r = 255; g = 255; b = 255; }

    uint32_t col = strip.gamma32(strip.Color(r, g, b));
    strip.setPixelColor(half - 1 - d, col);               // left half
    strip.setPixelColor(NUM_LEDS - half + d, col);        // right half
  }
}

void setup() {
  Serial.begin(BAUD);
  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.show();
}

void loop() {
  uint8_t level;
  if (readFrame(level)) {
    lastFrameMs = millis();
    haveFrame = true;
    visualize(level);
    // show() blocks interrupts for ~1ms; the host paces frames at ~60Hz, so
    // nothing is arriving while we're busy here.
    strip.show();
    return;
  }

  if (haveFrame && millis() - lastFrameMs < IDLE_TIMEOUT) return;  // wait for next frame
  haveFrame = false;

  // No host talking to us: run the standalone animation
  static uint32_t lastAnim = 0;
  if (millis() - lastAnim < 20) return;
  lastAnim = millis();
  switch (MODE) {
    case RAINBOW:     rainbow();    break;
    case PURPLE_WAVE: purpleWave(); break;
    case COLOR_TEST:  colorTest();  break;
  }
  strip.show();
}
