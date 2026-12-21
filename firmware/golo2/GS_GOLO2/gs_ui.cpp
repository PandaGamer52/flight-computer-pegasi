#include "gs_ui.h"
#include "pins.h"
#include <Adafruit_NeoPixel.h>

static Adafruit_NeoPixel led(1, PIN_LED_STATUS, NEO_GRB + NEO_KHZ800);

static const uint8_t STATE_COL[][3] = {
  {  0,   0,  80},   // CALIBRATING
  {255,  20, 147},   // READY
  {255,  50,   0},   // THRUSTING
  {255, 200,   0},   // COASTING
  {  0, 255,   0},   // DROGUE
  {  0, 200, 255},   // MAIN
  {255, 255, 255},   // TOUCHDOWN
};

void gs_ui_begin() {
  pinMode(PIN_BUZZER, OUTPUT);
  led.begin();
  led.setBrightness(120);
  gs_ui_led(255, 0, 0);
}

void gs_ui_led(uint8_t r, uint8_t g, uint8_t b) {
  led.setPixelColor(0, led.Color(r, g, b));
  led.show();
}

void gs_ui_state(uint8_t s) {
  if (s <= 6) gs_ui_led(STATE_COL[s][0], STATE_COL[s][1], STATE_COL[s][2]);
}

void gs_ui_error_blink() {
  for (int i = 0; i < 10; i++) { gs_ui_led(255, 0, 0); delay(120); gs_ui_led(0, 0, 0); delay(120); }
}

void gs_ui_star_wars() {
  const int wholenote = (60000 * 4) / 108;
  const int melody[] = { 466, 8, 466, 8, 466, 8, 698, 2, 1047, 2 };
  for (unsigned i = 0; i < sizeof(melody) / sizeof(melody[0]); i += 2) {
    int dur = wholenote / melody[i + 1];
    gs_ui_led(random(255), random(255), random(255));
    tone(PIN_BUZZER, melody[i], dur * 0.9);
    delay(dur);
    noTone(PIN_BUZZER);
  }
}
