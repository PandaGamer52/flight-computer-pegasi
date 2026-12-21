#include "flight.h"
#include "pins.h"
#include "config.h"
#include "sensors.h"
#include "nav.h"
#include "fsm.h"
#include "pyro.h"
#include "ui.h"
#include "flashrec.h"
#include "battery.h"
#include "link.h"
#include "usbcmd.h"

uint32_t last_100hz = 0;

void flight_begin() {
  if (!imu_ok()) {
    Serial.println("ERROR: IMU");
    while (1) { setLED(255,0,0); delay(200); setLED(0,0,0); delay(200); }
  }

  flash_boot_scan();

  calibrate_baro(200);
  kalman_init();

#ifdef BENCH_TEST
  Serial.println("BENCH_TEST");
#else
  Serial.println("VUELO REAL");
#endif
#ifdef BARO_NO_BLOQUEANTE
  Serial.println("BARO: no bloqueante OSR1024");
#else
  Serial.println("BARO: bloqueante OSR4096");
#endif

  playStarWars();
  setLED(0,0,0); delay(300);
  startBreathing(COL_CALIBRATING);

  last_100hz = millis();
  Serial.println("Listo.");
}

// Nuevo: telemetría con batería, continuidad y pyro para el G071
static void send_telem(uint32_t now, float ax, float gx) {
  F405Telem t;
  t.t_ms    = now;
  t.state   = (uint8_t)fsm.state;
  t.q0_s    = (int16_t)(q0 * 32000.0f);
  t.q1_s    = (int16_t)(q1 * 32000.0f);
  t.q2_s    = (int16_t)(q2 * 32000.0f);
  t.q3_s    = (int16_t)(q3 * 32000.0f);
  t.ax_g100 = (int16_t)((ax / 9.81f) * 100.0f);
  t.gx100   = (int16_t)(gx * 100.0f);
  t.alt_m   = x_bar(0,0);
  t.vel_ms  = x_bar(1,0);
  t.vbat_cV = (uint16_t)(battery_volts() * 100.0f);
  t.ibat_mA = (int16_t)constrain(battery_amps() * 1000.0f, -32000.0f, 32000.0f);
  t.bat_pct = battery_pct();
  t.cont    = pyro_bits_cont();
  t.pyro    = pyro_bits_state();
  t.flags   = 0;
  if (battery_low()) t.flags |= 0x02;
#ifdef BENCH_TEST
  t.flags |= 0x04;
#endif
  link_send_telem(t);
}

void flight_update(uint32_t now) {
  // Nuevo: si conectan el USB en tierra (antes del despegue) reinicia en modo Configuración
  if (fsm.state <= READY && usb_present()) NVIC_SystemReset();

#ifdef BARO_NO_BLOQUEANTE
  baro_service();
#endif

  if (now - last_100hz >= 10) {
    float dt = (now - last_100hz) / 1000.0f;
    last_100hz = now;
    if (dt < 0.005f) dt = 0.005f;
    if (dt > 0.050f) dt = 0.050f;
    if (fabsf(dt - kf_dt) > 0.002f) kalman_set_dt(dt);

#ifndef BARO_NO_BLOQUEANTE
    baro.update();
#endif

    sensors_event_t ev_a, ev_g, ev_t;
    imu.getEvent(&ev_a, &ev_g, &ev_t);

    float ax = ev_a.acceleration.x - AX_OFF;
    float ay = ev_a.acceleration.y - AY_OFF;
    float az = ev_a.acceleration.z - AZ_OFF;
    float gx = ev_g.gyro.x - GX_OFF;
    float gy = ev_g.gyro.y - GY_OFF;
    float gz = ev_g.gyro.z - GZ_OFF;

    MahonyUpdate(gx, gy, gz, ax, ay, az);

#ifdef BARO_NO_BLOQUEANTE
    if (baroReady) {
      float press_filt = filtroMediana(baroPressureGood);
      float alt_filt   = calculate_height(press_filt);
      g_net_accel = -(ay + 9.81f);
      kalman_step(g_net_accel, alt_filt);
    }
#else
    float press_filt = filtroMediana((float)baro.pressure);
    float alt_filt   = calculate_height(press_filt);
    g_net_accel = -(ay + 9.81f);
    kalman_step(g_net_accel, alt_filt);
#endif

    if (isnan(x_bar(0,0)) || isinf(x_bar(0,0)) ||
        isnan(x_bar(1,0)) || isinf(x_bar(1,0))) {
      x_bar.Fill(0.0f); P_bar.Fill(0.0f);
      P_bar(0,0) = P_bar(1,1) = P_bar(2,2) = 0.1f;
    }

    if (fsm.state >= THRUSTING && fsm.state < TOUCHDOWN) {
      if (x_bar(0,0) > max_alt) max_alt = x_bar(0,0);
      if (x_bar(1,0) > max_vel) max_vel = x_bar(1,0);
      float amag = sqrtf(ax*ax + ay*ay + az*az);
      if (amag > max_acc) max_acc = amag;
    }

    FlightState estado_antes = fsm.state;
    update_fsm(ax, ay, az, gx, gy, gz);
    if (fsm.state != estado_antes) on_state_change();

    send_telem(now, ax, gx);
  }
}
