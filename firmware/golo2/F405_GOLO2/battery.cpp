#include "battery.h"
#include "config.h"
#include <Wire.h>

static const uint8_t INA = 0x40;
static bool  ok = false;
static float vF = 0, iF = 0;
static uint32_t last = 0;

static bool wr16(uint8_t reg, uint16_t v) {
  Wire.beginTransmission(INA); Wire.write(reg); Wire.write(v >> 8); Wire.write(v & 0xFF);
  return Wire.endTransmission() == 0;
}
static bool rd16(uint8_t reg, uint16_t &v) {
  Wire.beginTransmission(INA); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(INA, (uint8_t)2) != 2) return false;
  v = (Wire.read() << 8) | Wire.read();
  return true;
}

bool battery_begin() {
  uint16_t man = 0, die = 0;
  ok = rd16(0xFE, man) && rd16(0xFF, die) && man == 0x5449 && die == 0x2260;
  if (!ok) return false;
  wr16(0x00, 0x4527);                                    // promedio 16, 1.1 ms, continuo
  float cal = 0.00512f / (0.001f * SHUNT_OHM);        // I_LSB = 1 mA
  wr16(0x05, (uint16_t)constrain(cal, 1.0f, 65535.0f));
  uint16_t raw;
  if (rd16(0x02, raw)) vF = raw * 1.25e-3f;
  return true;
}

bool battery_ok() { return ok; }

void battery_update(uint32_t now) {
  if (!ok || now - last < 100) return;                   // 10 Hz
  last = now;
  uint16_t rv, ri;
  if (!rd16(0x02, rv) || !rd16(0x04, ri)) return;
  float v = rv * 1.25e-3f;
  float i = (int16_t)ri * 1e-3f;
  vF += 0.1f * (v - vF);                                 // ~1 s de constante de tiempo
  iF += 0.3f * (i - iF);
}

float battery_volts()      { return vF; }
float battery_amps()       { return iF; }
float battery_cell_volts() { return BAT_CELLS ? vF / BAT_CELLS : 0; }

uint8_t battery_pct() {
  static const float T[][2] = {{3.30f,0},{3.61f,5},{3.69f,10},{3.73f,20},{3.77f,30},{3.80f,40},
                               {3.84f,50},{3.87f,60},{3.95f,70},{4.02f,80},{4.11f,90},{4.20f,100}};
  float c = battery_cell_volts();
  if (c <= T[0][0]) return 0;
  for (uint8_t k = 1; k < 12; k++)
    if (c <= T[k][0]) return (uint8_t)(T[k-1][1] + (c - T[k-1][0]) / (T[k][0] - T[k-1][0]) * (T[k][1] - T[k-1][1]));
  return 100;
}

bool battery_low()      { return ok && battery_cell_volts() < BAT_ALERT_CELL; }

bool battery_cells_mismatch() {
  if (!ok || vF < 1.0f) return false;
  float c = battery_cell_volts();
  return c < 3.0f || c > 4.35f;
}

bool battery_selftest(char *msg, size_t n) {
  if (!ok) { snprintf(msg, n, "INA226 no responde en 0x40"); return false; }
  snprintf(msg, n, "%.2f V, %.2f A, %uS al %u %%", vF, iF, BAT_CELLS, battery_pct());
  return !battery_cells_mismatch();
}
