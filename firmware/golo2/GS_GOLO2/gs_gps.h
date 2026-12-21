#pragma once
#include <Arduino.h>

struct GsGps { int32_t lat, lon; uint8_t sats; };

void gs_gps_begin();
void gs_gps_update();
const GsGps &gs_gps_data();
