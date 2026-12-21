#pragma once
#include <Arduino.h>

// ══════════════════════════════════════════════════════════════════
//  LED / BUZZER (LAZARUS)
// ══════════════════════════════════════════════════════════════════
struct Color { uint8_t r, g, b; };
constexpr Color COL_CALIBRATING = {255,   0,   0};
constexpr Color COL_READY       = {255,  20, 147};
constexpr Color COL_THRUSTING   = {255,  50,   0};
constexpr Color COL_COASTING    = {255, 200,   0};
constexpr Color COL_DROGUE      = {  0, 255,   0};
constexpr Color COL_MAIN        = {  0, 200, 255};
constexpr Color COL_TOUCHDOWN   = {255, 255, 255};
constexpr Color COL_USB         = {  0,  60, 255};   // nuevo: modo Configuración por USB

void ui_begin();
void setLED(uint8_t r, uint8_t g, uint8_t b);
void setLED(Color c);
void startBreathing(Color c);
void stopBreathing();
void updateBreathing();
void playStarWars();
void beep(uint16_t freq = 1000, uint16_t ms = 200);

// Nuevo, para Testeo
bool button_pressed();
void servo_test();
