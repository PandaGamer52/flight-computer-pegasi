#pragma once
#include <Arduino.h>
#include "gs_radio.h"
#include "gs_gps.h"

// Columnas de GS_LAZARUS y, al final, las nuevas de Golo 2
void csv_header();
void csv_print(const RxPacket &rx, const GsGps &gs);
