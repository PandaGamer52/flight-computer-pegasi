// ══════════════════════════════════════════════════════════════════
//  IGNITOR · EMISOR · placa BLANCA (Golo 2) · STM32F405
//  Mantener KEY (SW2, MCU_PUSH = PC10) 1 s  ->  manda el "1" (CMD_FIRE)
//  al G071 por UART; el G071 lo transmite por la E22 y espera el ACK
//  de la placa negra. El F405 avisa con LED y buzzer si llegó o no.
// ══════════════════════════════════════════════════════════════════
#include <Adafruit_NeoPixel.h>

#define PIN_KEY       PC10   // SW2 a GND, activo en BAJO
#define PIN_LED       PB12   // WS2812 STATUS
#define PIN_BUZZER    PC11
#define PIN_PYRO_EN   PB7    // esta placa no dispara: se dejan en bajo
#define PIN_PYRO1     PB8
#define PIN_PYRO2     PB9

#if STM32_CORE_VERSION_MAJOR >= 3
Uart SerialG071(PA10, PA9);
#else
HardwareSerial SerialG071(PA10, PA9);
#endif
Adafruit_NeoPixel led(1, PIN_LED, NEO_GRB + NEO_KHZ800);

const uint32_t HOLD_MS       = 1000;   // tiempo que hay que mantener KEY
const uint32_t DEBOUNCE_MS   = 30;
const uint32_t REPLY_TIMEOUT = 3000;   // si el G071 no contesta en este tiempo
const uint32_t HB_TIMEOUT_MS = 2500;   // latido del G071
const uint32_t RESULT_SHOW_MS = 1500;

const uint32_t UART_BAUD = 460800;
const uint8_t  SYNC1     = 0xBB;
const uint8_t  SYNC2     = 0x66;
const uint8_t  CMD_MAGIC = 0xC3;
const uint8_t  CMD_FIRE  = 0x01;       // el "1"
const uint32_t CMD_KEY   = 0;  // PON TU CLAVE (distinta de 0, la misma en los 4 sketches)
static_assert(CMD_KEY != 0, "Define tu CMD_KEY antes de compilar");
const uint8_t  ST_MAGIC  = 0xD1;

// Estados que reporta el G071
const uint8_t ST_IDLE   = 0;
const uint8_t ST_ACK    = 1;   // la negra confirmó
const uint8_t ST_NO_ACK = 2;   // se mandó pero no llegó confirmación
const uint8_t ST_BUSY   = 3;   // ya estaba enviando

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

enum UiState { UI_IDLE, UI_HOLD, UI_SENT, UI_OK, UI_FAIL };
UiState  ui        = UI_IDLE;
uint32_t uiT       = 0;

bool     keyRaw    = false;
bool     keyStable = false;
uint32_t keyEdgeT  = 0;
uint32_t holdT     = 0;
bool     waitRelease = false;

uint16_t fireId    = 0;
bool     g071Ok    = false;
bool     radioOk   = false;
uint32_t lastHbMs  = 0;

enum ParseState { P_SYNC1, P_SYNC2, P_LEN, P_DATA, P_CRC };
ParseState pst = P_SYNC1;
uint8_t rxBuf[16];
uint8_t rxLen = 0;
uint8_t rxIdx = 0;

uint32_t ledColor = 0xFFFFFFFF;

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

void sendFrame(const uint8_t* p, uint8_t len) {
  uint8_t hdr[3] = { SYNC1, SYNC2, len };
  uint8_t crc = crc8(&len, 1, 0);
  crc = crc8(p, len, crc);
  SerialG071.write(hdr, 3);
  SerialG071.write(p, len);
  SerialG071.write(crc);
}

void sendFire() {
  fireId++;
  CmdPkt c;
  c.magic = CMD_MAGIC;
  c.cmd   = CMD_FIRE;
  c.id    = fireId;
  c.key   = CMD_KEY;
  sendFrame((const uint8_t*)&c, sizeof(c));
  ui  = UI_SENT;
  uiT = millis();
  tone(PIN_BUZZER, 3000, 150);
  Serial.print(F("# KEY 1 s: enviando FIRE id="));
  Serial.println(fireId);
}

void onStatus(const uint8_t* p, uint8_t len) {
  if (len != sizeof(StatusPkt) || p[0] != ST_MAGIC) return;
  StatusPkt s;
  memcpy(&s, p, sizeof(s));
  lastHbMs = millis();
  g071Ok   = true;
  radioOk  = s.radioOk != 0;

  if (ui != UI_SENT || s.id != fireId) return;
  if (s.st == ST_ACK) {
    ui  = UI_OK;
    uiT = millis();
    tone(PIN_BUZZER, 2700, 400);
    Serial.print(F("# CONFIRMADO por la negra, intentos="));
    Serial.println(s.tries);
  } else if (s.st == ST_NO_ACK) {
    ui  = UI_FAIL;
    uiT = millis();
    tone(PIN_BUZZER, 400, 600);
    Serial.print(F("# SIN CONFIRMACION de la negra, intentos="));
    Serial.println(s.tries);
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
  while (SerialG071.available() > 0) parseByte((uint8_t)SerialG071.read());
  if (g071Ok && millis() - lastHbMs > HB_TIMEOUT_MS) {
    g071Ok = false;
    Serial.println(F("# G071 no contesta"));
  }
}

void keyTask() {
  uint32_t now = millis();
  bool r = digitalRead(PIN_KEY) == LOW;
  if (r != keyRaw) {
    keyRaw   = r;
    keyEdgeT = now;
  }
  if (now - keyEdgeT >= DEBOUNCE_MS && keyStable != keyRaw) {
    keyStable = keyRaw;
    if (keyStable) {
      holdT = now;
      if (!waitRelease && ui != UI_SENT) {
        ui = UI_HOLD;
        tone(PIN_BUZZER, 1500, 40);
      }
    } else {
      waitRelease = false;               // se soltó: queda listo para otro disparo
      if (ui == UI_HOLD) ui = UI_IDLE;   // se soltó antes de 1 s: no pasa nada
    }
  }
  if (ui == UI_HOLD && keyStable && now - holdT >= HOLD_MS) {
    waitRelease = true;                  // un disparo por pulsación
    sendFire();
  }
}

void uiTask() {
  uint32_t now = millis();
  if (ui == UI_SENT && now - uiT > REPLY_TIMEOUT) {
    ui  = UI_FAIL;
    uiT = now;
    tone(PIN_BUZZER, 400, 600);
    Serial.println(F("# El G071 no respondió al comando"));
  }
  if ((ui == UI_OK || ui == UI_FAIL) && now - uiT > RESULT_SHOW_MS) ui = UI_IDLE;

  switch (ui) {
    case UI_HOLD: {
      // ámbar parpadeando más rápido conforme se acerca al segundo
      uint32_t k = now - holdT;
      bool on = ((now / (k > HOLD_MS / 2 ? 60 : 150)) & 1) == 0;
      if (on) setLed(255, 120, 0); else setLed(0, 0, 0);
    } break;
    case UI_SENT: setLed(255, 255, 255); break;
    case UI_OK:   setLed(0, 0, 255);     break;
    case UI_FAIL: setLed(255, 0, 0);     break;
    default:
      if (!g071Ok || !radioOk) setLed(255, 0, 0);
      else                     setLed(0, 255, 0);
      break;
  }
}

void setup() {
  pinMode(PIN_PYRO_EN, OUTPUT);
  pinMode(PIN_PYRO1, OUTPUT);
  pinMode(PIN_PYRO2, OUTPUT);
  digitalWrite(PIN_PYRO_EN, LOW);
  digitalWrite(PIN_PYRO1, LOW);
  digitalWrite(PIN_PYRO2, LOW);

  pinMode(PIN_KEY, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);

  Serial.begin(115200);
  SerialG071.begin(UART_BAUD);

  led.begin();
  led.setBrightness(80);
  setLed(255, 0, 0);

  // Si arranca con KEY presionado no dispara hasta que se suelte
  keyRaw = keyStable = digitalRead(PIN_KEY) == LOW;
  waitRelease = keyStable;

  delay(500);
  Serial.println(F("# === IGNITOR EMISOR (blanca) F405 ==="));
  Serial.println(F("# Mantener KEY 1 s para enviar el 1"));
  tone(PIN_BUZZER, 2700, 60);
}

void loop() {
  uartTask();
  keyTask();
  uiTask();
}
