// ══════════════════════════════════════════════════════════════════
//  IGNITOR · EMISOR · placa BLANCA (Golo 2) · STM32G071 + E22 (SX1262)
//  Recibe el "1" del F405 por UART, lo transmite por LoRa y escucha el
//  ACK de la placa negra. Reintenta hasta FIRE_TRIES veces con el mismo
//  id (la negra dispara una sola vez por id) y le contesta al F405.
// ══════════════════════════════════════════════════════════════════
#include <SPI.h>
#include <RadioLib.h>

#define PIN_BUS_SCK    PA1
#define PIN_BUS_MISO   PA6
#define PIN_BUS_MOSI   PA7
#define PIN_LORA_NSS   PB0
#define PIN_LORA_DIO1  PA0
#define PIN_LORA_NRST  PA15
#define PIN_LORA_BUSY  PB4
#define PIN_LORA_RXEN  PA5
#define PIN_LORA_TXEN  PA4
#define PIN_SD_CS      PB1
#define PIN_LED_TELEM  PB5

// Mismos parámetros que el enlace que ya funcionaba con la negra (RFM95W)
#define RF_FREQ     915.0f
#define RF_BW       500.0f
#define RF_SF       7
#define RF_CR       5
#define RF_PWR      20
#define RF_PREAMBLE 8
#define RF_TCXO     1.8f

const uint32_t UART_BAUD     = 460800;
const uint8_t  SYNC1         = 0xBB;
const uint8_t  SYNC2         = 0x66;
const uint8_t  CMD_MAGIC     = 0xC3;
const uint8_t  ACK_MAGIC     = 0xA5;
const uint8_t  CMD_FIRE      = 0x01;
const uint32_t CMD_KEY       = 0;  // PON TU CLAVE (distinta de 0, la misma en los 4 sketches)
static_assert(CMD_KEY != 0, "Define tu CMD_KEY antes de compilar");
const uint8_t  ST_MAGIC      = 0xD1;

const uint8_t  ST_IDLE   = 0;
const uint8_t  ST_ACK    = 1;
const uint8_t  ST_NO_ACK = 2;

const uint8_t  FIRE_TRIES    = 5;
const uint32_t ACK_WINDOW_MS = 150;
const uint32_t HB_MS         = 1000;

struct __attribute__((packed)) CmdPkt {
  uint8_t  magic;
  uint8_t  cmd;
  uint16_t id;
  uint32_t key;
};
static_assert(sizeof(CmdPkt) == 8, "CmdPkt debe ser 8 bytes");

struct __attribute__((packed)) StatusPkt {
  uint8_t  magic;
  uint8_t  st;
  uint16_t id;
  uint8_t  tries;
  uint8_t  radioOk;
};
static_assert(sizeof(StatusPkt) == 6, "StatusPkt debe ser 6 bytes");

#if STM32_CORE_VERSION_MAJOR >= 3
Uart SerialF405(PB_7, PB_6);
#else
HardwareSerial SerialF405(PB_7, PB_6);
#endif
SX1262 radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1, PIN_LORA_NRST, PIN_LORA_BUSY);

bool     radioOk = false;
uint32_t lastHb  = 0;

enum ParseState { P_SYNC1, P_SYNC2, P_LEN, P_DATA, P_CRC };
ParseState pst = P_SYNC1;
uint8_t rxBuf[16];
uint8_t rxLen = 0;
uint8_t rxIdx = 0;

uint8_t crc8(const uint8_t* d, uint8_t len, uint8_t crc) {
  for (uint8_t i = 0; i < len; i++) {
    crc ^= d[i];
    for (uint8_t b = 0; b < 8; b++) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

void sendStatus(uint8_t st, uint16_t id, uint8_t tries) {
  StatusPkt s;
  s.magic   = ST_MAGIC;
  s.st      = st;
  s.id      = id;
  s.tries   = tries;
  s.radioOk = radioOk ? 1 : 0;
  uint8_t len    = sizeof(s);
  uint8_t hdr[3] = { SYNC1, SYNC2, len };
  uint8_t crc    = crc8(&len, 1, 0);
  crc = crc8((const uint8_t*)&s, len, crc);
  SerialF405.write(hdr, 3);
  SerialF405.write((const uint8_t*)&s, len);
  SerialF405.write(crc);
  lastHb = millis();
}

// Espera el ACK con el mismo id dentro de la ventana
bool waitAck(uint16_t id) {
  if (radio.startReceive() != RADIOLIB_ERR_NONE) return false;
  uint32_t t0 = millis();
  while (millis() - t0 < ACK_WINDOW_MS) {
    if (digitalRead(PIN_LORA_DIO1) == HIGH) {
      size_t len = radio.getPacketLength();
      uint8_t buf[16];
      if (len > sizeof(buf)) len = sizeof(buf);
      int16_t st = radio.readData(buf, len);
      if (st == RADIOLIB_ERR_NONE && len == sizeof(CmdPkt)) {
        CmdPkt a;
        memcpy(&a, buf, sizeof(a));
        if (a.magic == ACK_MAGIC && a.cmd == CMD_FIRE && a.key == CMD_KEY && a.id == id) {
          radio.standby();
          return true;
        }
      }
      radio.startReceive();   // paquete ajeno: sigue escuchando
    }
  }
  radio.standby();
  return false;
}

void fire(const CmdPkt& c) {
  if (!radioOk) {
    sendStatus(ST_NO_ACK, c.id, 0);
    return;
  }
  digitalWrite(PIN_LED_TELEM, HIGH);
  bool ok = false;
  uint8_t n = 0;
  while (!ok && n < FIRE_TRIES) {
    n++;
    radio.transmit((uint8_t*)&c, sizeof(c));
    ok = waitAck(c.id);
  }
  digitalWrite(PIN_LED_TELEM, LOW);
  sendStatus(ok ? ST_ACK : ST_NO_ACK, c.id, n);
}

void onFrame(const uint8_t* p, uint8_t len) {
  if (len != sizeof(CmdPkt)) return;
  CmdPkt c;
  memcpy(&c, p, sizeof(c));
  if (c.magic != CMD_MAGIC || c.cmd != CMD_FIRE || c.key != CMD_KEY) return;
  fire(c);
}

void parseByte(uint8_t b) {
  switch (pst) {
    case P_SYNC1:
      if (b == SYNC1) pst = P_SYNC2;
      break;
    case P_SYNC2:
      if (b == SYNC2)      pst = P_LEN;
      else if (b == SYNC1) pst = P_SYNC2;
      else                 pst = P_SYNC1;
      break;
    case P_LEN:
      if (b > 0 && b <= sizeof(rxBuf)) {
        rxLen = b;
        rxIdx = 0;
        pst   = P_DATA;
      } else {
        pst = P_SYNC1;
      }
      break;
    case P_DATA:
      rxBuf[rxIdx++] = b;
      if (rxIdx >= rxLen) pst = P_CRC;
      break;
    case P_CRC: {
      uint8_t c = crc8(&rxLen, 1, 0);
      c = crc8(rxBuf, rxLen, c);
      if (c == b) onFrame(rxBuf, rxLen);
      pst = P_SYNC1;
    } break;
  }
}

void setup() {
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_LORA_NSS, OUTPUT);
  digitalWrite(PIN_LORA_NSS, HIGH);
  pinMode(PIN_LED_TELEM, OUTPUT);
  digitalWrite(PIN_LED_TELEM, LOW);

  SerialF405.begin(UART_BAUD);

  SPI.setMOSI(PIN_BUS_MOSI);
  SPI.setMISO(PIN_BUS_MISO);
  SPI.setSCLK(PIN_BUS_SCK);
  SPI.begin();

  int16_t st = radio.begin(RF_FREQ, RF_BW, RF_SF, RF_CR,
                           RADIOLIB_SX126X_SYNC_WORD_PRIVATE,
                           RF_PWR, RF_PREAMBLE, RF_TCXO, false);
  if (st == RADIOLIB_ERR_NONE) {
    radio.setRfSwitchPins(PIN_LORA_RXEN, PIN_LORA_TXEN);
    radio.setCurrentLimit(140.0f);
    radio.standby();
    radioOk = true;
  }

  // 1 parpadeo largo = radio OK, 5 cortos = falla
  uint8_t n = radioOk ? 1 : 5;
  for (uint8_t i = 0; i < n; i++) {
    digitalWrite(PIN_LED_TELEM, HIGH);
    delay(radioOk ? 600 : 80);
    digitalWrite(PIN_LED_TELEM, LOW);
    delay(120);
  }

  while (SerialF405.available() > 0) SerialF405.read();
  sendStatus(ST_IDLE, 0, 0);
}

void loop() {
  while (SerialF405.available() > 0) parseByte((uint8_t)SerialF405.read());
  if (millis() - lastHb >= HB_MS) sendStatus(ST_IDLE, 0, 0);
}
