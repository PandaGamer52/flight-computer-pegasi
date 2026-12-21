#pragma once
#include <Arduino.h>
#include "golo_protocol.h"

bool    sdlog_begin();                       // abre logNNN.csv como G071_LAZARUS
void    sdlog_write(const FlightPacketV2 &p); // una línea por cada telemetría nueva del F405
void    sdlog_update(uint32_t now);          // cierre por inactividad
void    sdlog_close();
bool    sdlog_ok();
bool    sdlog_open();
int32_t sdlog_size_mb();                 // tamaño de la tarjeta, MB (-1 sin tarjeta)
int32_t sdlog_log_num();                 // NNN del logNNN.csv abierto
