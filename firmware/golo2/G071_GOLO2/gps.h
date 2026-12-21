#pragma once
#include <Arduino.h>
#include "golo_protocol.h"

bool gps_begin();                  // misma secuencia que G071_LAZARUS (9600 -> 115200, 40 Hz, AIRBORNE4g)
void gps_update(uint32_t now);
bool gps_ok();
bool gps_fix();
const GpsMsg &gps_data();          // lat/lon/alt/vel/sats del último PVT
