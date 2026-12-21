#include "sensors.h"
#include "pins.h"
#include <SPI.h>
#include <Wire.h>

MS5611             baro(BARO_CS, SPI);
Adafruit_LSM6DSO32 imu;
static bool imuOk = false, magOk = false;

// ══════════════════════════════════════════════════════════════════
//  BARO NO BLOQUEANTE — OSR 1024 (2.28 ms máx de conversión) con
//  tick de 5 ms garantiza que NUNCA se lee el ADC durante conversión
//  (el bug que corrompía las lecturas y hacía divergir el Kalman)
// ══════════════════════════════════════════════════════════════════
#ifdef BARO_NO_BLOQUEANTE
enum BaroPhase : uint8_t { BARO_WAIT_P, BARO_WAIT_T };
BaroPhase baroPhase = BARO_WAIT_P;
uint32_t  baroD1 = 0, baroD2 = 0;
uint32_t  last_baro_tick = 0;
constexpr uint32_t BARO_TICK_MS = 5;
bool      baroReady = false;

float   baroPressureGood = 0.0f;
uint8_t baroRejects      = 0;

bool baro_plausible(float p) {
  if (p < 30000.0f || p > 120000.0f) return false;
  if (baroPressureGood == 0.0f) { baroPressureGood = p; return true; }
  if (fabsf(p - baroPressureGood) > 500.0f) {
    if (++baroRejects >= 5) { baroPressureGood = p; baroRejects = 0; return true; }
    return false;
  }
  baroRejects = 0;
  baroPressureGood = p;
  return true;
}

bool baro_service() {
  uint32_t now = millis();
  if (now - last_baro_tick < BARO_TICK_MS) return false;
  last_baro_tick = now;
  uint32_t raw;
  bool nuevo = false;
  if (baroPhase == BARO_WAIT_P) {
    if (baro.readRawResult(raw)) baroD1 = raw;
    baro.startTemperature();
    baroPhase = BARO_WAIT_T;
  } else {
    if (baro.readRawResult(raw)) baroD2 = raw;
    if (baroD1 != 0 && baroD2 != 0) {
      baro.computeMeasurement(baroD1, baroD2);
      if (baro_plausible((float)baro.pressure)) {
        baroReady = true;
        nuevo = true;
      }
    }
    baro.startPressure();
    baroPhase = BARO_WAIT_P;
  }
  return nuevo;
}
#endif

// ── IIS2MDC (nuevo, solo para Testeo) ──
static const uint8_t MAG_ADDR = 0x1E;
static void magWrite(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(MAG_ADDR); Wire.write(reg); Wire.write(v); Wire.endTransmission();
}
static bool magReadN(uint8_t reg, uint8_t *dst, uint8_t n) {
  Wire.beginTransmission(MAG_ADDR); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MAG_ADDR, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) dst[i] = Wire.read();
  return true;
}

bool sensors_begin() {
  pinMode(BARO_CS, OUTPUT); digitalWrite(BARO_CS, HIGH);
  SPI.begin();

  imuOk = imu.begin_SPI(IMU_CS);
  if (imuOk) {
    imu.setAccelRange(LSM6DSO32_ACCEL_RANGE_32_G);
    imu.setGyroRange(LSM6DS_GYRO_RANGE_2000_DPS);
    imu.setAccelDataRate(LSM6DS_RATE_104_HZ);
    imu.setGyroDataRate(LSM6DS_RATE_104_HZ);
  }

#ifdef BARO_NO_BLOQUEANTE
  baro.begin(); baro.setOSR(MS5611_OSR_1024); delay(100);
  baro.startPressure();
  baroPhase      = BARO_WAIT_P;
  baroD1 = baroD2 = 0;
  baroReady      = false;
  last_baro_tick = millis();
#else
  baro.begin(); baro.setOSR(MS5611_OSR_4096); delay(100);
#endif

  // I2C2 nuevo. Ojo: el Wire por defecto usa PB7 (PYRO_EN) como SDA,
  // por eso se cambian los pines ANTES de Wire.begin().
  Wire.setSCL(I2C_SCL_PIN);
  Wire.setSDA(I2C_SDA_PIN);
  Wire.begin();
  Wire.setClock(400000);
  uint8_t who = 0;
  magOk = magReadN(0x4F, &who, 1) && who == 0x40;
  if (magOk) {
    magWrite(0x60, 0x8C);   // compensación de temperatura, 100 Hz, continuo
    magWrite(0x61, 0x02);   // cancelación de offset
    magWrite(0x62, 0x10);   // BDU
  }
  return imuOk;
}

bool imu_ok() { return imuOk; }
bool mag_ok() { return magOk; }

void imu_read_raw(ImuSample &s) {
  sensors_event_t ev_a, ev_g, ev_t;
  imu.getEvent(&ev_a, &ev_g, &ev_t);
  s.ax = ev_a.acceleration.x; s.ay = ev_a.acceleration.y; s.az = ev_a.acceleration.z;
  s.gx = ev_g.gyro.x;         s.gy = ev_g.gyro.y;         s.gz = ev_g.gyro.z;
}

void imu_read(ImuSample &s) {
  imu_read_raw(s);
  s.ax -= AX_OFF; s.ay -= AY_OFF; s.az -= AZ_OFF;
  s.gx -= GX_OFF; s.gy -= GY_OFF; s.gz -= GZ_OFF;
}

float baro_pressure_now() {
#ifdef BARO_NO_BLOQUEANTE
  return baroPressureGood;
#else
  baro.update();
  return (float)baro.pressure;
#endif
}

bool mag_read(float &x, float &y, float &z) {
  if (!magOk) return false;
  uint8_t b[6];
  if (!magReadN(0x68, b, 6)) return false;
  const float k = 0.15f;   // 1.5 mG/LSB
  x = (int16_t)(b[0] | (b[1] << 8)) * k;
  y = (int16_t)(b[2] | (b[3] << 8)) * k;
  z = (int16_t)(b[4] | (b[5] << 8)) * k;
  return true;
}

bool imu_selftest(char *msg, size_t n) {
  if (!imuOk) { snprintf(msg, n, "LSM6DSO32 no responde por SPI"); return false; }
  ImuSample s; imu_read(s);
  float g = sqrtf(s.ax * s.ax + s.ay * s.ay + s.az * s.az);
  snprintf(msg, n, "ax %.2f ay %.2f az %.2f m/s2, |g| %.2f", s.ax, s.ay, s.az, g);
  return g > 8.8f && g < 10.8f;
}

bool baro_selftest(char *msg, size_t n) {
  float p = baro_pressure_now();
  bool ok = p > 30000.0f && p < 110000.0f;
  if (!ok) snprintf(msg, n, "MS5611 sin lectura valida (%.0f Pa)", p);
  else     snprintf(msg, n, "%.0f Pa, %.1f C", p, baro.temperature / 100.0f);
  return ok;
}

bool mag_selftest(char *msg, size_t n) {
  if (!magOk) { snprintf(msg, n, "IIS2MDC no responde en 0x1E"); return false; }
  float x, y, z; mag_read(x, y, z);
  float b = sqrtf(x * x + y * y + z * z);
  snprintf(msg, n, "%.1f uT", b);
  return b > 15.0f && b < 120.0f;
}
