#include "ui.h"
#include "pins.h"
#include <Adafruit_NeoPixel.h>
#include <Servo.h>
#include <IWatchdog.h>

#define NOTE_AS3 233
#define NOTE_C4  262
#define NOTE_D4  294
#define NOTE_DS4 311
#define NOTE_E4  330
#define NOTE_F4  349
#define NOTE_G4  392

Adafruit_NeoPixel led(1, LED_PIN, NEO_GRB + NEO_KHZ800);

bool     breathing = false;
uint32_t breath_t0 = 0;
Color    breath_col = COL_READY;
constexpr uint32_t BREATH_PERIOD = 2500;

int tempo     = 85;
int wholenote = (60000 * 4) / tempo;
int melody[]  = {
  NOTE_G4,8, NOTE_C4,8, NOTE_DS4,16, NOTE_F4,16,
  NOTE_G4,8, NOTE_C4,8, NOTE_DS4,16, NOTE_F4,16,
  NOTE_G4,8, NOTE_C4,8, NOTE_E4,16,  NOTE_F4,16,
  NOTE_G4,8, NOTE_C4,8, NOTE_E4,16,  NOTE_F4,16,
  NOTE_G4,-4, NOTE_C4,-4,
  NOTE_DS4,16, NOTE_F4,16, NOTE_G4,4, NOTE_C4,4,
  NOTE_DS4,16, NOTE_F4,16,
  NOTE_D4,-1,
  NOTE_F4,-4, NOTE_AS3,-4,
  NOTE_DS4,16, NOTE_D4,16, NOTE_F4,4, NOTE_AS3,-4,
  NOTE_DS4,16, NOTE_D4,16, NOTE_C4,-1
};
int notes = sizeof(melody) / sizeof(melody[0]) / 2;

void ui_begin() {
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  led.begin(); led.setBrightness(120); setLED(COL_CALIBRATING);
}

void setLED(uint8_t r, uint8_t g, uint8_t b) {
  led.setPixelColor(0, led.Color(r, g, b)); led.show();
}
void setLED(Color c) { setLED(c.r, c.g, c.b); }

void startBreathing(Color c) {
  breathing = true; breath_col = c; breath_t0 = millis();
}
void stopBreathing() { breathing = false; }

void updateBreathing() {
  if (!breathing) return;
  uint32_t t  = (millis() - breath_t0) % BREATH_PERIOD;
  float phase = (float)t / BREATH_PERIOD;
  float bright = (sinf(2.0f * PI * phase - PI / 2.0f) + 1.0f) / 2.0f;
  bright = 0.05f + 0.95f * bright;
  setLED((uint8_t)(breath_col.r * bright),
         (uint8_t)(breath_col.g * bright),
         (uint8_t)(breath_col.b * bright));
}

void playStarWars() {
  for (int i = 0; i < notes * 2; i += 2) {
    int noteDur;
    if (melody[i+1] > 0) noteDur = wholenote / melody[i+1];
    else { noteDur = wholenote / abs(melody[i+1]); noteDur *= 1.5f; }
    setLED(random(255), random(255), random(255));
    tone(BUZZER_PIN, melody[i], noteDur * 0.9);
    delay(noteDur);
    noTone(BUZZER_PIN);
  }
}

void beep(uint16_t freq, uint16_t ms) {
  tone(BUZZER_PIN, freq, ms); delay(ms + 20); noTone(BUZZER_PIN);
}

bool button_pressed() { return digitalRead(BUTTON_PIN) == LOW; }

void servo_test() {
  const uint8_t pins[4] = {PWM1_PIN, PWM2_PIN, PWM3_PIN, PWM4_PIN};
  Servo s[4];
  for (uint8_t i = 0; i < 4; i++) { s[i].attach(pins[i]); s[i].write(90); }
  for (uint8_t k = 0; k < 8; k++) { delay(100); IWatchdog.reload(); }
  for (uint8_t i = 0; i < 4; i++) s[i].write(0);
  for (uint8_t k = 0; k < 8; k++) { delay(100); IWatchdog.reload(); }
  for (uint8_t i = 0; i < 4; i++) s[i].detach();
}
