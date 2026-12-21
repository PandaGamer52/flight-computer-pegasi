#pragma once
#include <Arduino.h>

void gs_ui_begin();
void gs_ui_led(uint8_t r, uint8_t g, uint8_t b);
void gs_ui_state(uint8_t state);    // color por estado, igual que GS_LAZARUS
void gs_ui_error_blink();           // rojo parpadeando (radio sin responder)
void gs_ui_star_wars();
