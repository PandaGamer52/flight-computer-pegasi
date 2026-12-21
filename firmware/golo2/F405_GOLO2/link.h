#pragma once
#include <Arduino.h>
#include "golo_protocol.h"

// ══════════════════════════════════════════════════════════════════
//  ENLACE G071 · misma UART y velocidad que LAZARUS (PA10/PA9, 460800).
//  Cambio: la trama lleva un byte de tipo y la telemetría trae batería,
//  continuidad y pyro (F405Telem en golo_protocol.h).
// ══════════════════════════════════════════════════════════════════
void link_begin();
void link_update(uint32_t now);              // GPS y respuestas del G071
void link_send_telem(const F405Telem &t);
void link_send_cmd(const LinkCmd &c);
bool link_wait_resp(uint8_t cmd, LinkResp &r, uint32_t timeoutMs);
const GpsMsg &link_gps();
int32_t link_gps_age();                      // ms desde el último GPS del G071 (-1 = nunca)
