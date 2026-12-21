#pragma once
#include <Arduino.h>
#include <MS5611.h>
#include <Adafruit_LSM6DSO32.h>
#include "config.h"

extern MS5611             baro;
extern Adafruit_LSM6DSO32 imu;

#ifdef BARO_NO_BLOQUEANTE
extern bool  baroReady;
extern float baroPressureGood;
bool baro_service();
#endif

bool sensors_begin();            // IMU, baro, I2C2 (INA226 + IIS2MDC); regresa true si la IMU respondió
bool imu_ok();

// Nuevo, para el modo USB
struct ImuSample { float ax, ay, az, gx, gy, gz; };
void  imu_read(ImuSample &s);    // con AX_OFF..GZ_OFF, igual que el lazo de vuelo
void  imu_read_raw(ImuSample &s);
float baro_pressure_now();       // una lectura (bloqueante o la última buena)
bool  mag_ok();
bool  mag_read(float &x, float &y, float &z);   // µT
bool  imu_selftest(char *msg, size_t n);
bool  baro_selftest(char *msg, size_t n);
bool  mag_selftest(char *msg, size_t n);
