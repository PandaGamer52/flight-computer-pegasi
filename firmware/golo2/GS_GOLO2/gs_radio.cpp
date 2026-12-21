#include "gs_radio.h"
#include "pins.h"
#include "gs_ui.h"
#include <SPI.h>
#include <RadioLib.h>

static SX1276 radio = new Module(PIN_LORA_CS, PIN_LORA_DIO0, PIN_LORA_RST, RADIOLIB_NC);
static volatile bool rxDone = false;
static bool ok = false;
static constexpr uint8_t V1_LEN = 40;   // FlightPacket de LAZARUS

static void onRxDone() { rxDone = true; }

bool gs_radio_begin() {
  SPI.setSCLK(PIN_SPI_SCK);
  SPI.setMISO(PIN_SPI_MISO);
  SPI.setMOSI(PIN_SPI_MOSI);
  SPI.begin();

  int st = radio.begin(916.0f, 250.0f, 7, 5, RADIOLIB_SX127X_SYNC_WORD, 20, 8);
  if (st != RADIOLIB_ERR_NONE) {
    Serial.print("[ERROR] LoRa "); Serial.println(st);
    gs_ui_error_blink();     // antes se quedaba aquí para siempre
    return false;
  }
  radio.setPacketReceivedAction(onRxDone);
  radio.startReceive();
  ok = true;
  return true;
}

bool gs_radio_receive(RxPacket &out) {
  if (!ok || !rxDone) return false;
  rxDone = false;

  uint8_t buf[sizeof(FlightPacketV2)] = {};
  size_t len = radio.getPacketLength();
  if (len != V1_LEN && len != sizeof(FlightPacketV2)) {   // tamaño raro: se descarta
    radio.startReceive();
    return false;
  }
  int st = radio.readData(buf, len);
  out.rssi = radio.getRSSI();
  out.snr  = radio.getSNR();
  radio.startReceive();
  if (st != RADIOLIB_ERR_NONE) return false;

  memcpy(&out.pkt, buf, sizeof(FlightPacketV2));   // con 40 B lo nuevo queda en 0
  if (len == V1_LEN) out.pkt.pkt_ver = 1;
  return true;
}
