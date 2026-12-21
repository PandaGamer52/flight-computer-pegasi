// ─────────────────────────────────────────────────────────────
//  GOLO Labs · Golo 2 · STM32G071 (radio, GPS y microSD)
//
//  Recibe la telemetría del F405, le agrega el GPS, la manda por
//  LoRa (E22-900M22S / SX1262) y la guarda en la microSD.
//  Si falla la SD o el GPS, sigue transmitiendo: nada se queda
//  en while(true).
//
//  Arduino IDE: placa "Generic STM32G0 series", número de parte
//  "Generic G071GBUx". USB support: None.
// ─────────────────────────────────────────────────────────────
#include "pins.h"
#include "radio.h"
#include "gps.h"
#include "sdlog.h"
#include "link.h"

void setup() {
  pinMode(PIN_TELEM_LED, OUTPUT);
  for (int i = 0; i < 6; i++) { digitalWrite(PIN_TELEM_LED, i & 1); delay(80); }
  digitalWrite(PIN_TELEM_LED, LOW);

  link_begin();
  radio_begin();      // SPI1 compartido con la SD
  sdlog_begin();
  gps_begin();
}

void loop() {
  uint32_t now = millis();
  link_update(now);   // tramas del F405: telemetría y comandos de prueba
  gps_update(now);
  sdlog_update(now);
  radio_update(now);
}
