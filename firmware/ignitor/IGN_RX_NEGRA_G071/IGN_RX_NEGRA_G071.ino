// ══════════════════════════════════════════════════════════════════
//  IGNITOR · RECEPTOR · placa NEGRA · STM32G071 + RFM95W (SX1276)
//  Pines según el esquemático P.E.G.A.S.I. (negra), STM32G071GBU6.
//  Recibe el "1" (CMD_FIRE) por LoRa, lo pasa por UART al F405 de la
//  negra y, cuando el F405 confirma que prendió PB8/PB9, responde un
//  ACK por LoRa a la blanca.
// ══════════════════════════════════════════════════════════════════
#include <SPI.h>
#include <RadioLib.h>

#define PIN_SPI_SCK    PA1    // MCU2_SCK
#define PIN_SPI_MISO   PA6    // MCU2_MISO
#define PIN_SPI_MOSI   PA7    // MCU2_MOSI
#define PIN_RFM_CS     PA0    // RFM_CS
#define PIN_RFM_RST    PA11   // RFM_RST (pin 18, PA11[PA9])
#define PIN_RFM_DIO0   PB0    // RFM_DIO0
#define PIN_SD_CS      PB1    // SD_CS (se deja en alto)
#define PIN_LED        PB5    // MC2_LED1 (TELEM)

#define RF_FREQ     915.0f
#define RF_BW       500.0f
#define RF_SF       7
#define RF_CR       5
#define RF_PWR      20
#define RF_PREAMBLE 8

const uint32_t UART_BAUD   = 460800;
const uint8_t  SYNC1       = 0xBB;
const uint8_t  SYNC2       = 0x66;
const uint8_t  CMD_MAGIC   = 0xC3;
const uint8_t  ACK_MAGIC   = 0xA5;
const uint8_t  CMD_FIRE    = 0x01;
const uint32_t CMD_KEY     = 0;  // PON TU CLAVE (distinta de 0, la misma en los 4 sketches)
static_assert(CMD_KEY != 0, "Define tu CMD_KEY antes de compilar");
const uint8_t  ST_MAGIC    = 0xD1;
const uint8_t  ST_IDLE     = 0;
const uint8_t  ST_FIRED    = 1;   // el F405 prendió (o ya había prendido) ese id

const uint32_t F405_REPLY_MS = 60;    // espera de la confirmación del F405
const uint32_t HB_TIMEOUT_MS = 2500;  // latido del F405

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
  uint8_t  firing;
  uint8_t  rsv;
};
static_assert(sizeof(StatusPkt) == 6, "StatusPkt debe ser 6 bytes");

#if STM32_CORE_VERSION_MAJOR >= 3
Uart SerialF405(PB_7, PB_6);
#else
HardwareSerial SerialF405(PB_7, PB_6);
#endif
SX1276 radio = new Module(PIN_RFM_CS, PIN_RFM_DIO0, PIN_RFM_RST, RADIOLIB_NC);

volatile bool rxFlag = false;

bool     f405Ok    = false;
bool     f405Fire  = false;
uint32_t lastHbMs  = 0;
bool     gotReply  = false;
uint16_t replyId   = 0;
uint32_t blinkT    = 0;

enum ParseState { P_SYNC1, P_SYNC2, P_LEN, P_DATA, P_CRC };
ParseState pst = P_SYNC1;
uint8_t rxBuf[16];
uint8_t rxLen = 0;
uint8_t rxIdx = 0;

void onDio0(void) {
  rxFlag = true;
}

uint8_t crc8(const uint8_t* d, uint8_t len, uint8_t crc) {
  for (uint8_t i = 0; i < len; i++) {
    crc ^= d[i];
    for (uint8_t b = 0; b < 8; b++) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

void sendFrame(const uint8_t* p, uint8_t len) {
  uint8_t hdr[3] = { SYNC1, SYNC2, len };
  uint8_t crc = crc8(&len, 1, 0);
  crc = crc8(p, len, crc);
  SerialF405.write(hdr, 3);
  SerialF405.write(p, len);
  SerialF405.write(crc);
}

void onStatus(const uint8_t* p, uint8_t len) {
  if (len != sizeof(StatusPkt) || p[0] != ST_MAGIC) return;
  StatusPkt s;
  memcpy(&s, p, sizeof(s));
  lastHbMs = millis();
  f405Ok   = true;
  f405Fire = s.firing != 0;
  if (s.st == ST_FIRED) {
    gotReply = true;
    replyId  = s.id;
  }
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
      if (c == b) onStatus(rxBuf, rxLen);
      pst = P_SYNC1;
    } break;
  }
}

void uartTask() {
  while (SerialF405.available() > 0) parseByte((uint8_t)SerialF405.read());
  if (f405Ok && millis() - lastHbMs > HB_TIMEOUT_MS) {
    f405Ok   = false;
    f405Fire = false;
  }
}

void sendAck(uint16_t id) {
  CmdPkt a;
  a.magic = ACK_MAGIC;
  a.cmd   = CMD_FIRE;
  a.id    = id;
  a.key   = CMD_KEY;
  radio.transmit((uint8_t*)&a, sizeof(a));
}

void handlePacket() {
  size_t len = radio.getPacketLength();
  uint8_t buf[64];
  if (len > sizeof(buf)) len = sizeof(buf);
  int16_t st = radio.readData(buf, len);

  if (st != RADIOLIB_ERR_NONE || len != sizeof(CmdPkt)) {
    radio.startReceive();
    return;
  }
  CmdPkt c;
  memcpy(&c, buf, sizeof(c));
  if (c.magic != CMD_MAGIC || c.cmd != CMD_FIRE || c.key != CMD_KEY) {
    radio.startReceive();
    return;
  }

  // Pasa el 1 al F405 y espera su confirmación
  gotReply = false;
  sendFrame(buf, sizeof(CmdPkt));
  uint32_t t0 = millis();
  while (!(gotReply && replyId == c.id) && millis() - t0 < F405_REPLY_MS) {
    uartTask();
  }

  // ACK solo si el F405 confirmó; si no, la blanca reintenta
  if (gotReply && replyId == c.id) sendAck(c.id);
  radio.startReceive();
  rxFlag = false;

  blinkT = millis();
}

// LED TELEM: fijo = listo, parpadeo lento = el F405 no contesta,
// apagado 300 ms = acaba de llegar un paquete, parpadeo rápido = falla de radio
void ledTask() {
  uint32_t now = millis();
  bool on;
  if (now - blinkT < 300) on = false;
  else if (!f405Ok)       on = ((now / 500) & 1) == 0;
  else                    on = true;
  digitalWrite(PIN_LED, on ? HIGH : LOW);
}

void setup() {
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_RFM_CS, OUTPUT);
  digitalWrite(PIN_RFM_CS, HIGH);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);

  SerialF405.begin(UART_BAUD);

  SPI.setSCLK(PIN_SPI_SCK);
  SPI.setMISO(PIN_SPI_MISO);
  SPI.setMOSI(PIN_SPI_MOSI);
  SPI.begin();

  int16_t st = radio.begin(RF_FREQ, RF_BW, RF_SF, RF_CR,
                           RADIOLIB_SX127X_SYNC_WORD, RF_PWR, RF_PREAMBLE, 0);
  if (st != RADIOLIB_ERR_NONE) {
    while (true) {
      digitalWrite(PIN_LED, !digitalRead(PIN_LED));
      delay(80);
    }
  }

  radio.setDio0Action(onDio0, RISING);
  radio.startReceive();

  while (SerialF405.available() > 0) SerialF405.read();
}

void loop() {
  if (rxFlag) {
    rxFlag = false;
    handlePacket();
  }
  uartTask();
  ledTask();
}
