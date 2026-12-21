#include "pyro.h"
#include "pins.h"
#include "config.h"

PyroCh pyroDrogue{PYRO_DROGUE_PIN};
PyroCh pyroMain{PYRO_MAIN_PIN};
bool   pyroArmed = false;

static uint8_t enUsers = 0;      // canales que necesitan PYRO_EN
static bool    contEn  = false;  // PYRO_EN prendido para leer continuidad

static void en_update() {
  digitalWrite(PYRO_EN_PIN, (enUsers > 0 || contEn) ? HIGH : LOW);
}

void pyro_safe_init() {
  pinMode(PYRO_DROGUE_PIN, OUTPUT); digitalWrite(PYRO_DROGUE_PIN, LOW);
  pinMode(PYRO_MAIN_PIN,   OUTPUT); digitalWrite(PYRO_MAIN_PIN,   LOW);
  pinMode(PYRO_EN_PIN,     OUTPUT); digitalWrite(PYRO_EN_PIN,     LOW);
  analogReadResolution(12);
}

void pyro_arm(bool on) {
  pyroArmed = on;
}

static void pyro_start(PyroCh& p) {
  enUsers++; en_update();          // 1) PYRO_EN en alto
  p.t0     = millis();
  p.active = true;
  p.fired  = true;
  p.phase  = 1;
}

void pyro_fire(PyroCh& p) {
  if (p.fired || !pyroArmed) return;
  pyro_start(p);
}

bool pyro_test_fire(PyroCh& p) {
  if (p.active) return false;
  pyro_start(p);
  return true;
}

void pyro_service_ch(PyroCh& p) {
  if (!p.active) return;
  uint32_t dt = millis() - p.t0;
  if (p.phase == 1 && dt >= PYRO_EN_LEAD_MS) {          // 2) cerillo en alto
    digitalWrite(p.pin, HIGH);
    p.t0 = millis();
    p.phase = 2;
  } else if (p.phase == 2 && dt >= PYRO_PULSE_MS) {     // 3) cerillo en bajo
    digitalWrite(p.pin, LOW);
    p.active = false;
    p.phase = 0;
    if (enUsers) enUsers--;                             // 4) PYRO_EN en bajo si nadie más lo usa
    en_update();
  }
}

void pyro_service() {
  pyro_service_ch(pyroDrogue);
  pyro_service_ch(pyroMain);
}

// ── Continuidad ──
bool     contDrogueOk   = false;
bool     contMainOk     = false;
float    contDrogueV    = 0.0f;
float    contMainV      = 0.0f;
uint32_t lastContSample = 0;
static uint32_t contT0 = 0;
static bool     contFresh = false;

void task_continuity() {
  uint32_t now = millis();
  if (!contEn) {
    if (now - lastContSample < 250) return;
    lastContSample = now;
    contEn = true; en_update();         // PYRO_EN en alto para tener voltaje en PYROH
    contT0 = now;
    return;
  }
  if (now - contT0 < CONT_SETTLE_MS) return;
  float v1 = analogRead(PYRO_CONT_DROGUE_PIN) * (3.3f / 4095.0f);
  float v2 = analogRead(PYRO_CONT_MAIN_PIN)   * (3.3f / 4095.0f);
  contEn = false; en_update();
  contDrogueV  = v1;
  contMainV    = v2;
  contDrogueOk = v1 > CONT_THRESHOLD_V;
  contMainOk   = v2 > CONT_THRESHOLD_V;
  contFresh    = true;
}

bool pyro_continuity_ok() {
  if (!PYRO_CONT_ENABLE) return true;
  return contDrogueOk && contMainOk;
}

bool pyro_cont_fresh() { bool f = contFresh; contFresh = false; return f; }

float pyro_cont_expected(float vbat) {
  return vbat > 1.0f ? (vbat - 0.4f) * CONT_DIVIDER : 0.0f;   // 0.4 V del Schottky D2
}

uint8_t pyro_bits_cont() {
  uint8_t b = 0;
  b |= contDrogueOk ? 0x01 : 0x02;
  b |= contMainOk   ? 0x04 : 0x08;
  return b;
}

uint8_t pyro_bits_state() {
  uint8_t b = 0;
  if (digitalRead(PYRO_EN_PIN)) b |= 0x01;
  if (pyroDrogue.phase == 2)    b |= 0x02;
  if (pyroMain.phase == 2)      b |= 0x04;
  if (pyroDrogue.fired)         b |= 0x08;
  if (pyroMain.fired)           b |= 0x10;
  if (pyroArmed)                b |= 0x20;
  return b;
}
