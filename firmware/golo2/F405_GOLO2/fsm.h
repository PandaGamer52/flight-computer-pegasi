#pragma once
#include <Arduino.h>

// ══════════════════════════════════════════════════════════════════
//  FSM (LAZARUS)
// ══════════════════════════════════════════════════════════════════
enum FlightState : uint8_t {
  CALIBRATING = 0, READY, THRUSTING,
  COASTING, DROGUE, MAIN_CHUTE, TOUCHDOWN
};
extern const char* STATE_NAMES[];

struct FSM_t {
  FlightState state   = CALIBRATING;
  FlightState prev    = CALIBRATING;
  uint16_t    mem[3]  = {0,0,0};
  uint32_t    thrust_t = 0;
  float old_ax=0, old_ay=0, old_az=0;
  float old_gx=0, old_gy=0, old_gz=0;
};
extern FSM_t fsm;

void fsm_change_state(FlightState nuevo);
void update_fsm(float ax, float ay, float az, float gx, float gy, float gz);
void on_state_change();
