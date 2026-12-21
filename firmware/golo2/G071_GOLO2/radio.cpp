#include "radio.h"
#include "pins.h"
#include <SPI.h>
#include <RadioLib.h>

static SX1262 radio = new Module(PIN_E22_CS, PIN_E22_DIO1, PIN_E22_RST, PIN_E22_BUSY);

static float    freqMHz = 916.0f, bwKHz = 250.0f;
static uint8_t  sf = 7, cr = 5;
static int8_t   powerDbm = 22;
static uint16_t txIntervalMs = 25;            // como LAZARUS: manda en cuanto termina el anterior (~49 ms en el aire)

static int16_t  status = RADIOLIB_ERR_UNKNOWN;
static bool     ok = false, txBusy = false, havePkt = false, ledState = false;
static uint32_t txStartMs = 0, lastTxMs = 0;
static FlightPacketV2 pkt;
static volatile bool txDone = false;
static constexpr uint32_t TX_TIMEOUT_MS = 120;

static void onTxDone() { txDone = true; }

bool radio_begin() {
  SPI.setMOSI(PIN_SPI_MOSI2);
  SPI.setMISO(PIN_SPI_MISO2);
  SPI.setSCLK(PIN_SPI_SCK2);
  SPI.begin();

  radio.setRfSwitchPins(PIN_E22_RXEN, PIN_E22_TXEN);
  // TCXO de 1.8 V en DIO3 (E22-900M22S). Si falla, prueba sin TCXO.
  status = radio.begin(freqMHz, bwKHz, sf, cr, RADIOLIB_SX126X_SYNC_WORD_PRIVATE, powerDbm, 8, 1.8f, false);
  if (status != RADIOLIB_ERR_NONE) {
    status = radio.begin(freqMHz, bwKHz, sf, cr, RADIOLIB_SX126X_SYNC_WORD_PRIVATE, powerDbm, 8, 0.0f, false);
  }
  ok = (status == RADIOLIB_ERR_NONE);
  if (ok) {
    radio.setCurrentLimit(140.0f);
    radio.setPacketSentAction(onTxDone);
  } else {
    // sin radio: LED parpadea rápido 1 s y seguimos (la SD sigue grabando)
    for (int i = 0; i < 10; i++) { digitalWrite(PIN_TELEM_LED, HIGH); delay(50); digitalWrite(PIN_TELEM_LED, LOW); delay(50); }
  }
  return ok;
}

bool    radio_ok()     { return ok; }
int16_t radio_status() { return status; }

void radio_set_packet(const FlightPacketV2 &p) { pkt = p; havePkt = true; }

void radio_update(uint32_t now) {
  if (!ok) return;
  if (txBusy) {
    if (txDone || digitalRead(PIN_E22_DIO1) == HIGH) {
      txDone = false;
      radio.finishTransmit();
      txBusy = false;
      ledState = !ledState;
      digitalWrite(PIN_TELEM_LED, ledState);
    } else if (now - txStartMs > TX_TIMEOUT_MS) {
      radio.finishTransmit();
      txBusy = false;
      digitalWrite(PIN_TELEM_LED, HIGH);
    }
    return;
  }
  if (!havePkt || now - lastTxMs < txIntervalMs) return;
  txDone = false;
  int16_t st = radio.startTransmit((uint8_t *)&pkt, sizeof(pkt));
  if (st == RADIOLIB_ERR_NONE) { txBusy = true; txStartMs = now; lastTxMs = now; }
  status = st;
}

bool radio_apply(const LinkCmd &c) {
  if (!ok) return false;
  while (txBusy) radio_update(millis());
  bool good = true;
  if (c.mhz > 0) { good &= radio.setFrequency(c.mhz) == RADIOLIB_ERR_NONE;          freqMHz = c.mhz; }
  if (c.bw > 0)  { good &= radio.setBandwidth(c.bw) == RADIOLIB_ERR_NONE;           bwKHz = c.bw; }
  if (c.sf)      { good &= radio.setSpreadingFactor(c.sf) == RADIOLIB_ERR_NONE;     sf = c.sf; }
  if (c.cr)      { good &= radio.setCodingRate(c.cr) == RADIOLIB_ERR_NONE;          cr = c.cr; }
  good &= radio.setOutputPower(c.power) == RADIOLIB_ERR_NONE;                        powerDbm = c.power;
  if (c.txIntervalMs >= 20) txIntervalMs = c.txIntervalMs;
  return good;
}

float radio_noise_rssi() {
  if (!ok) return 0;
  while (txBusy) radio_update(millis());
  radio.startReceive();
  delay(5);
  float r = radio.getRSSI(false);   // RSSI instantáneo = piso de ruido
  radio.standby();
  return r;
}
