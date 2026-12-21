#include "fsm.h"
#include "pins.h"
#include "config.h"
#include "nav.h"
#include "pyro.h"
#include "ui.h"
#include "flashrec.h"

const char* STATE_NAMES[] = {
  "CALIBRATING","READY","THRUSTING",
  "COASTING","DROGUE","MAIN","TOUCHDOWN"
};

FSM_t fsm;

void fsm_change_state(FlightState nuevo) {
  fsm.prev = fsm.state; fsm.state = nuevo;
  fsm.mem[0] = fsm.mem[1] = fsm.mem[2] = 0;
  if (nuevo == THRUSTING) fsm.thrust_t = millis();
}

void fsm_calibrating(float ax, float ay, float az,
                     float gx, float gy, float gz) {
  if (fabsf(fsm.old_ax-ax) < ALLOWED_ACC_ERR  &&
      fabsf(fsm.old_ay-ay) < ALLOWED_ACC_ERR  &&
      fabsf(fsm.old_az-az) < ALLOWED_ACC_ERR  &&
      fabsf(fsm.old_gx-gx) < ALLOWED_GYRO_ERR &&
      fabsf(fsm.old_gy-gy) < ALLOWED_GYRO_ERR &&
      fabsf(fsm.old_gz-gz) < ALLOWED_GYRO_ERR) {
    fsm.mem[0]++;
  } else {
    if (fsm.mem[0] > MOTION_ALERT_MIN) tone(BUZZER_PIN, 1500, 120);
    fsm.mem[0] = 0;
  }
  fsm.old_ax=ax; fsm.old_ay=ay; fsm.old_az=az;
  fsm.old_gx=gx; fsm.old_gy=gy; fsm.old_gz=gz;

  if (fsm.mem[0] > THRESH_CALIB) {
    if (pyro_continuity_ok()) {
      fsm_change_state(READY);
    } else {
      fsm.mem[0] = THRESH_CALIB;
      static uint32_t lastContBeep = 0;
      if (millis() - lastContBeep > 2000) {
        lastContBeep = millis();
        tone(BUZZER_PIN, 600, 150);
        Serial.println("WARN: sin continuidad en pyros, no se arma");
      }
    }
  }
}

void fsm_ready(float ax, float ay, float az) {
  float mag2 = ax*ax + ay*ay + az*az;
  if (mag2 > LIFTOFF_THRESH * LIFTOFF_THRESH) fsm.mem[1]++;
  else fsm.mem[1] = 0;
  if (fsm.mem[1] > THRESH_LIFTOFF) fsm_change_state(THRUSTING);
}

void fsm_thrusting() {
  float accel_kf = g_net_accel + x_bar(2,0);
  if (accel_kf < 0) fsm.mem[0]++;
  else              fsm.mem[0] = 0;
  if (fsm.mem[0] > THRESH_COASTING) fsm_change_state(COASTING);
}

void fsm_coasting() {
  if (x_bar(1,0) < 0) fsm.mem[0]++;
  if (fsm.mem[0] > THRESH_APOGEE) {
    if ((millis() - fsm.thrust_t) < MIN_THRUST_APOGEE)
      fsm_change_state(TOUCHDOWN);
    else
      fsm_change_state(DROGUE);
  }
}

void fsm_drogue() {
  if (x_bar(0,0) < MAIN_ALTITUDE_M) fsm.mem[0]++;
  else                               fsm.mem[0] = 0;
  if (fsm.mem[0] > THRESH_MAIN) fsm_change_state(MAIN_CHUTE);
}

void fsm_main() {
  if (fabsf(x_bar(1,0)) < VEL_TOUCHDOWN) fsm.mem[0]++;
  else                                    fsm.mem[0] = 0;
  if (fsm.mem[0] > THRESH_TOUCHDOWN) fsm_change_state(TOUCHDOWN);
}

void update_fsm(float ax, float ay, float az,
                float gx, float gy, float gz) {
  switch (fsm.state) {
    case CALIBRATING: fsm_calibrating(ax,ay,az,gx,gy,gz); break;
    case READY:       fsm_ready(ax,ay,az);                 break;
    case THRUSTING:   fsm_thrusting();                     break;
    case COASTING:    fsm_coasting();                      break;
    case DROGUE:      fsm_drogue();                        break;
    case MAIN_CHUTE:  fsm_main();                          break;
    case TOUCHDOWN:   break;
    default:          break;
  }
}

void on_state_change() {
  stopBreathing();
  Serial.print(">>> "); Serial.println(STATE_NAMES[fsm.state]);
  switch (fsm.state) {
    case CALIBRATING:
      startBreathing(COL_CALIBRATING);
      pyro_arm(false);
      break;
    case READY:
      startBreathing(COL_READY);
      pyro_arm(true);
      break;
    case THRUSTING:   setLED(COL_THRUSTING); break;
    case COASTING:    setLED(COL_COASTING);  break;
    case DROGUE:
      setLED(COL_DROGUE);
      pyro_fire(pyroDrogue);
      flash_save_record(1);
      tone(BUZZER_PIN, 1200, 400);
      break;
    case MAIN_CHUTE:
      setLED(COL_MAIN);
      pyro_fire(pyroMain);
      break;
    case TOUCHDOWN:
      setLED(COL_TOUCHDOWN);
      pyro_arm(false);
      flash_save_record(2);
      tone(BUZZER_PIN, 800, 400);
      break;
  }
}
