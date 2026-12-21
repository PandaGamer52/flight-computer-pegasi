#pragma once
#include <Arduino.h>

void flight_begin();             // la parte de vuelo del setup() de LAZARUS
void flight_update(uint32_t now);// el lazo de 100 Hz de LAZARUS
