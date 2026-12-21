#pragma once
#include <Arduino.h>
#include <BasicLinearAlgebra.h>
using namespace BLA;

// ══════════════════════════════════════════════════════════════════
//  FILTROS / KALMAN / MAHONY (LAZARUS, sin cambios)
// ══════════════════════════════════════════════════════════════════
extern Matrix<3,3> Ad, GdQGdT, P_bar;
extern Matrix<3,1> Bd, x_bar;
extern Matrix<1,3> H;
extern float R_kf, p_initial, g_net_accel, kf_dt;
extern float q0, q1, q2, q3;

float filtroMediana(float v);
float calculate_height(float Pa);
void  calibrate_baro(uint16_t n = 200);
void  kalman_set_dt(float dt);
void  kalman_init();
float R_interpolation(float vel);
void  kalman_step(float net_accel, float alt_agl);
void  MahonyUpdate(float gx, float gy, float gz, float ax, float ay, float az);
