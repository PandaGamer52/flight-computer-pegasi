// ─────────────────────────────────────────────────────────────
//  GOLO Labs · Estación terrena (RFM95W / SX1276)
//
//  Recibe el paquete del Golo por LoRa y lo imprime en CSV a
//  115200 por el puerto serie, igual que GS_LAZARUS. Golo 2 agrega
//  al final: vbat,ibat,bat_pct,cont1,cont2,pyro,flags.
//  Si llega un paquete viejo de 40 B (LAZARUS), esas columnas
//  salen vacías y todo lo demás igual.
//
//  Placa: la misma que usabas para GS_LAZARUS.
// ─────────────────────────────────────────────────────────────
#include "pins.h"
#include "gs_ui.h"
#include "gs_radio.h"
#include "gs_gps.h"
#include "csv_out.h"

void setup() {
  Serial.begin(115200);
  delay(300);
  gs_ui_begin();
  gs_radio_begin();     // si falla, parpadea rojo y avisa por serie
  gs_gps_begin();
  csv_header();
}

void loop() {
  gs_gps_update();
  RxPacket rx;
  if (gs_radio_receive(rx)) {
    gs_ui_state(rx.pkt.state);
    csv_print(rx, gs_gps_data());
  }
}
