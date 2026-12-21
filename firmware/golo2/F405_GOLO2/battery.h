#pragma once
#include <Arduino.h>

// INA226 en I2C2 (0x40, A0 = A1 = GND), shunt R39 entre BATT+ y BATT_IN.
bool  battery_begin();           // llamar después de sensors_begin() (inicia Wire)
bool  battery_ok();
void  battery_update(uint32_t now);
float battery_volts();           // filtrado ~1 s
float battery_amps();
float battery_cell_volts();
uint8_t battery_pct();           // tabla LiPo por celda
bool  battery_low();             // debajo de BAT_ALERT_CELL
bool  battery_cells_mismatch();  // el voltaje no cuadra con BAT_CELLS
bool  battery_selftest(char *msg, size_t n);
