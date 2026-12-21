#pragma once
#include <Arduino.h>
#include "golo_protocol.h"

// Valores por defecto = RFM95W de la estación terrena (916 MHz, BW 250, SF7, CR 4/5)
bool    radio_begin();
bool    radio_ok();
int16_t radio_status();                        // último código de RadioLib
void    radio_update(uint32_t now);
void    radio_set_packet(const FlightPacketV2 &p);  // el siguiente que se manda
bool    radio_apply(const LinkCmd &c);         // cambia frecuencia, SF, potencia...
float   radio_noise_rssi();
