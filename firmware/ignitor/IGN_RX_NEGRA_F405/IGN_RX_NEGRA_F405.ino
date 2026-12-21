// ══════════════════════════════════════════════════════════════════
//  IGNITOR · RECEPTOR · placa NEGRA · STM32F405
//  Recibe el "1" (CMD_FIRE) del G071 por UART (PA10/PA9, igual que la
//  Golo) y pone PB8 y PB9 en ALTO 500 ms. Confirma al G071 para que
//  éste mande el ACK por radio. Reintentos con el mismo id no vuelven
//  a disparar.
// ══════════════════════════════════════════════════════════════════
#include <Adafruit_NeoPixel.h>

// Pines según el esquemático P.E.G.A.S.I. (negra)
#define PIN_PYRO1     PB8    // MCU_PYRO1 -> Q20
#define PIN_PYRO2     PB9    // MCU_PYRO2 -> Q20
#define PIN_LEDPYRO1  PB1    // MCU_LEDPYRO1
#define PIN_LEDPYRO2  PB0    // MCU_LEDPYRO2
#define PIN_LED       PB10   // MCU_LEDSTATUS (WS2812)
#define PIN_BUZZER    PC11   // MCU_BUZZ

const uint32_t FIRE_MS   = 500;    // tiempo en alto de PB8/PB9
const uint32_t DUP_MS    = 5000;   // ventana para ignorar el mismo id
const uint32_t HB_MS     = 1000;

const uint32_t UART_BAUD = 460800;
const uint8_t  SYNC1     = 0xBB;
const uint8_t  SYNC2     = 0x66;
const uint8_t  CMD_MAGIC = 0xC3;
const uint8_t  CMD_FIRE  = 0x01;
const uint32_t CMD_KEY   = 0;  // PON TU CLAVE (distinta de 0, la misma en los 4 sketches)
static_assert(CMD_KEY != 0, "Define tu CMD_KEY antes de compilar");
const uint8_t  ST_MAGIC  = 0xD1;
const uint8_t  ST_IDLE   = 0;
const uint8_t  ST_FIRED  = 1;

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
Uart SerialG071(PA10, PA9);
#else
HardwareSerial SerialG071(PA10, PA9);
#endif
Adafruit_NeoPixel led(1, PIN_LED, NEO_GRB + NEO_KHZ800);

bool     firing     = false;
uint32_t fireT      = 0;
bool     haveLastId = false;
uint16_t lastId     = 0;
uint32_t lastIdMs   = 0;
uint32_t lastHb     = 0;
uint32_t ledColor   = 0xFFFFFFFF;

enum ParseState { P_SYNC1, P_SYNC2, P_LEN, P_DATA, P_CRC };
ParseState pst = P_SYNC1;
uint8_t rxBuf[16];
uint8_t rxLen = 0;
uint8_t rxIdx = 0;

void setLed(uint8_t r, uint8_t g, uint8_t b) {
  uint32_t c = led.Color(r, g, b);
  if (c == ledColor) return;
  ledColor = c;
  led.setPixelColor(0, c);
  led.show();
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

void sendStatus(uint8_t st, uint16_t id) {
  StatusPkt s;
  s.magic  = ST_MAGIC;
  s.st     = st;
  s.id     = id;
  s.firing = firing ? 1 : 0;
  s.rsv    = 0;
  uint8_t len    = sizeof(s);
  uint8_t hdr[3] = { SYNC1, SYNC2, len };
  uint8_t crc    = crc8(&len, 1, 0);
  crc = crc8((const uint8_t*)&s, len, crc);
  SerialG071.write(hdr, 3);
  SerialG071.write((const uint8_t*)&s, len);
  SerialG071.write(crc);
  lastHb = millis();
}

void pyroOff() {
  digitalWrite(PIN_PYRO1, LOW);
  digitalWrite(PIN_PYRO2, LOW);
  digitalWrite(PIN_LEDPYRO1, LOW);
  digitalWrite(PIN_LEDPYRO2, LOW);
}

void fireStart() {
  digitalWrite(PIN_PYRO1, HIGH);
  digitalWrite(PIN_PYRO2, HIGH);
  digitalWrite(PIN_LEDPYRO1, HIGH);
  digitalWrite(PIN_LEDPYRO2, HIGH);
  firing = true;
  fireT  = millis();
  tone(PIN_BUZZER, 3000);
  Serial.println(F("# FIRE: PB8 y PB9 en ALTO"));
}

void fireTask() {
  if (firing && millis() - fireT >= FIRE_MS) {
    pyroOff();
    noTone(PIN_BUZZER);
    firing = false;
    Serial.println(F("# FIRE: terminado, todo en bajo"));
    sendStatus(ST_IDLE, lastId);
  }
}

void onCommand(const uint8_t* p, uint8_t len) {
  if (len != sizeof(CmdPkt)) return;
  CmdPkt c;
  memcpy(&c, p, sizeof(c));
  if (c.magic != CMD_MAGIC || c.cmd != CMD_FIRE || c.key != CMD_KEY) return;

  bool dup = haveLastId && c.id == lastId && (millis() - lastIdMs < DUP_MS);
  if (!dup && !firing) fireStart();
  haveLastId = true;
  lastId     = c.id;
  lastIdMs   = millis();

  sendStatus(ST_FIRED, c.id);
  Serial.print(dup ? F("# 1 repetido id=") : F("# 1 recibido id="));
  Serial.println(c.id);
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
      if (c == b) onCommand(rxBuf, rxLen);
      pst = P_SYNC1;
    } break;
  }
}

void setup() {
  // Salidas en bajo antes que cualquier otra cosa
  pinMode(PIN_PYRO1, OUTPUT);
  pinMode(PIN_PYRO2, OUTPUT);
  pinMode(PIN_LEDPYRO1, OUTPUT);
  pinMode(PIN_LEDPYRO2, OUTPUT);
  pyroOff();

  Serial.begin(115200);
  SerialG071.begin(UART_BAUD);
  pinMode(PIN_BUZZER, OUTPUT);

  led.begin();
  led.setBrightness(80);
  setLed(255, 0, 0);

  delay(500);
  Serial.println(F("# === IGNITOR RECEPTOR (negra) F405 ==="));
  while (SerialG071.available() > 0) SerialG071.read();
  sendStatus(ST_IDLE, 0);
  tone(PIN_BUZZER, 2700, 60);
}

void loop() {
  while (SerialG071.available() > 0) parseByte((uint8_t)SerialG071.read());
  fireTask();
  if (millis() - lastHb >= HB_MS) sendStatus(ST_IDLE, lastId);

  if (firing) setLed(255, 255, 255);
  else        setLed(0, 255, 0);
}
