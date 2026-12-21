#pragma once
#include <Arduino.h>
#include "golo_protocol.h"

void    link_begin();
void    link_update(uint32_t now);   // telemetría y comandos del F405; GPS de regreso a 10 Hz
uint8_t link_status();               // bits G071_*
