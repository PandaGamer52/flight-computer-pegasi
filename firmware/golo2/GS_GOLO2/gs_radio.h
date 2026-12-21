#pragma once
#include <Arduino.h>
#include "golo_protocol.h"

// Mismos parámetros que el Golo: 916 MHz, BW 250, SF7, CR 4/5, sync 0x12
struct RxPacket {
  FlightPacketV2 pkt;   // si llegó un paquete de 40 B, pkt_ver = 1 y lo nuevo en 0
  float rssi, snr;
};

bool gs_radio_begin();
bool gs_radio_receive(RxPacket &out);   // true cuando hay un paquete válido
