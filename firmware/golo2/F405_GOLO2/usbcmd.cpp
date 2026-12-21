#include "usbcmd.h"
#include "pins.h"
#include "config.h"
#include "sensors.h"
#include "nav.h"
#include "pyro.h"
#include "battery.h"
#include "flashrec.h"
#include "link.h"
#include "ui.h"
#include <ArduinoJson.h>
#include <IWatchdog.h>

#define FW_VERSION "2.0.0"

// ── Detección de USB ──
static bool     usbInit = false, usbState = false;
static uint32_t usbChange = 0;

bool usb_present() {
  if (!usbInit) {                       // primera vez: 50 ms en alto seguidos
    pinMode(USB_DET_PIN, INPUT);
    usbInit = true;
    uint32_t t0 = millis();
    usbState = true;
    while (millis() - t0 < 50) if (!digitalRead(USB_DET_PIN)) { usbState = false; break; }
    usbChange = millis();
    return usbState;
  }
  bool raw = digitalRead(USB_DET_PIN);
  if (raw == usbState) usbChange = millis();
  else if (millis() - usbChange > 50) { usbState = raw; usbChange = millis(); }
  return usbState;
}

// ── Estado ──
static char     line[256];
static uint16_t lineLen = 0;
static uint16_t streamHz = 0;
static uint32_t lastStream = 0, lastImu = 0, lastBaro = 0;
static float    lastPress = 0;
static uint16_t confirmCode = 0;
static uint32_t confirmMs = 0;
static PyroCh  *fireCh = nullptr;
static uint8_t  firePh = 0;

static void sendDoc(JsonDocument &d) { serializeJson(d, Serial); Serial.println(); }

static void reply(bool ok, const char *c, const char *msg = nullptr) {
  JsonDocument d; d["ok"] = ok ? 1 : 0; d["c"] = c;
  if (msg) d["msg"] = msg;
  sendDoc(d);
}

static bool codeOk(JsonDocument &in) {
  const char *code = in["code"] | "";
  bool ok = confirmCode && millis() - confirmMs < 10000 && atoi(code) == confirmCode;
  confirmCode = 0;
  return ok;
}

void usbcmd_begin() {
  pyro_arm(false);
  stopBreathing(); setLED(COL_USB);
  kalman_init();
  flash_boot_scan();          // también imprime los registros guardados
  beep(1800, 80);
}

// ── Comandos ──
static void cmdHello() {
  JsonDocument d;
  d["ok"] = 1; d["c"] = "hello"; d["board"] = "golo2"; d["fw"] = FW_VERSION; d["mode"] = "usb";
#ifdef BENCH_TEST
  d["bench"] = 1;
#else
  d["bench"] = 0;
#endif
  d["cfgFromFlash"] = config_from_flash(); d["mission"] = MISSION;
  d["jedec"] = flash_jedec(); d["recPage"] = flashPage; d["nextFlight"] = flightNum;
  sendDoc(d);
}

static void cmdCfgGet() {
  JsonDocument d;
  d["ok"] = 1; d["c"] = "cfg_get"; d["mission"] = MISSION; d["seq"] = config_seq();
  JsonObject o = d["cfg"].to<JsonObject>();
  for (uint8_t i = 0; i < CFG_FIELD_COUNT; i++) o[CFG_FIELDS[i].name] = config_get(CFG_FIELDS[i]);
  sendDoc(d);
}

static void cmdCfgSet(JsonDocument &in) {
  const char *k = in["k"] | "";
  if (!strcmp(k, "MISSION")) {
    strncpy(MISSION, in["v"] | "", sizeof(MISSION) - 1);
    MISSION[sizeof(MISSION) - 1] = 0;
    return reply(true, "cfg_set");
  }
  float v = in["v"] | NAN;
  if (!config_set(k, v)) {
    JsonDocument d; d["ok"] = 0; d["c"] = "cfg_set"; d["k"] = k;
    for (uint8_t i = 0; i < CFG_FIELD_COUNT; i++)
      if (!strcmp(CFG_FIELDS[i].name, k)) { d["lo"] = CFG_FIELDS[i].lo; d["hi"] = CFG_FIELDS[i].hi; }
    d["msg"] = "fuera de rango o campo desconocido";
    return sendDoc(d);
  }
  if (!strncmp(k, "NOISE_", 6)) kalman_init();
  reply(true, "cfg_set");
}

static void pushRadioCfg() {
  LinkCmd c = {};
  c.cmd = CMD_RADIO_CFG; c.mhz = LORA_MHZ; c.bw = LORA_BW; c.sf = LORA_SF; c.cr = LORA_CR;
  c.power = LORA_POWER; c.txIntervalMs = LORA_TX_MS;
  link_send_cmd(c);
}

static void cmdCfgSave() {
  bool ok = config_save();
  if (ok) pushRadioCfg();
  JsonDocument d; d["ok"] = ok; d["c"] = "cfg_save"; d["seq"] = config_seq(); sendDoc(d);
}

static void cmdTest(JsonDocument &in) {
  const char *s = in["s"] | "";
  char msg[96] = "";
  bool ok = false;
  if      (!strcmp(s, "imu"))   ok = imu_selftest(msg, sizeof(msg));
  else if (!strcmp(s, "baro"))  ok = baro_selftest(msg, sizeof(msg));
  else if (!strcmp(s, "mag"))   ok = mag_selftest(msg, sizeof(msg));
  else if (!strcmp(s, "ina"))   ok = battery_selftest(msg, sizeof(msg));
  else if (!strcmp(s, "flash")) {
    ok = flash_selftest();
    snprintf(msg, sizeof(msg), "JEDEC %06lX, %s", (unsigned long)flash_jedec(), ok ? "lectura y escritura correctas" : "falla");
  } else if (!strcmp(s, "sd") || !strcmp(s, "radio") || !strcmp(s, "gps")) {
    LinkCmd c = {};
    c.cmd = !strcmp(s, "sd") ? CMD_TEST_SD : !strcmp(s, "radio") ? CMD_TEST_RADIO : CMD_TEST_GPS;
    link_send_cmd(c);
    LinkResp r;
    if (!link_wait_resp(c.cmd, r, 2500)) snprintf(msg, sizeof(msg), "el G071 no contesto");
    else {
      ok = r.ok;
      if (c.cmd == CMD_TEST_SD)    if (ok) snprintf(msg, sizeof(msg), "microSD de %ld MB, grabando log%03ld.csv", (long)r.v1, (long)r.v2); else snprintf(msg, sizeof(msg), "sin microSD (se revisa al encender el G071)");
      if (c.cmd == CMD_TEST_RADIO) snprintf(msg, sizeof(msg), "SX1262 codigo %ld, ruido %ld dBm", (long)r.v1, (long)r.v2);
      if (c.cmd == CMD_TEST_GPS)   snprintf(msg, sizeof(msg), ok ? "%ld satelites, %s" : "el MAX-M10S no respondio al G071", (long)r.v1, r.v2 ? "con fix 3D" : "sin fix todavia");
    }
  } else { return reply(false, "test", "sensor desconocido"); }
  JsonDocument d; d["ok"] = ok; d["c"] = "test"; d["s"] = s; d["msg"] = msg; sendDoc(d);
}

static void cmdCalImu() {
  // La Golo quieta 5 s. El eje que ve ~1 g conserva la gravedad; los demás van a 0.
  const uint16_t N = 500;
  double sa[3] = {0}, sg[3] = {0}, sq[3] = {0};
  for (uint16_t i = 0; i < N; i++) {
    ImuSample s; imu_read_raw(s);
    float a[3] = {s.ax, s.ay, s.az}, g[3] = {s.gx, s.gy, s.gz};
    for (uint8_t k = 0; k < 3; k++) { sa[k] += a[k]; sq[k] += a[k] * a[k]; sg[k] += g[k]; }
    delay(10); IWatchdog.reload();
    if (i % 100 == 0) { JsonDocument p; p["c"] = "cal"; p["s"] = "imu"; p["progress"] = i / 5; sendDoc(p); }
  }
  float off[6], maxStd = 0;
  for (uint8_t k = 0; k < 3; k++) {
    float m = sa[k] / N, sd = sqrtf(fmaxf(0, sq[k] / N - m * m));
    if (sd > maxStd) maxStd = sd;
    float ref = (m > 4.9f) ? 9.81f : (m < -4.9f) ? -9.81f : 0.0f;
    off[k] = m - ref; off[k + 3] = sg[k] / N;
  }
  if (maxStd > 0.15f) return reply(false, "cal", "se movio durante la calibracion");
  AX_OFF = off[0]; AY_OFF = off[1]; AZ_OFF = off[2];
  GX_OFF = off[3]; GY_OFF = off[4]; GZ_OFF = off[5];
  bool ok = config_save();
  JsonDocument d; d["ok"] = ok; d["c"] = "cal"; d["s"] = "imu";
  JsonArray a = d["off"].to<JsonArray>(); for (uint8_t k = 0; k < 6; k++) a.add(off[k]);
  sendDoc(d);
}

static void cmdCont() {
  pyro_cont_fresh();
  uint32_t t0 = millis();
  while (!pyro_cont_fresh() && millis() - t0 < 400) { task_continuity(); IWatchdog.reload(); }
  float vb = battery_volts();
  JsonDocument d; d["ok"] = 1; d["c"] = "cont"; d["vbat"] = vb; d["expected"] = pyro_cont_expected(vb);
  JsonArray a = d["ch"].to<JsonArray>();
  JsonObject o1 = a.add<JsonObject>(); o1["v"] = contDrogueV; o1["ok"] = contDrogueOk;
  JsonObject o2 = a.add<JsonObject>(); o2["v"] = contMainV;   o2["ok"] = contMainOk;
  sendDoc(d);
}

static void cmdPyroFire(JsonDocument &in) {
  int ch = in["ch"] | 0;
  if (ch != 1 && ch != 2)            return reply(false, "pyro_fire", "canal 1 (drogue) o 2 (main)");
  if (!codeOk(in))                   return reply(false, "pyro_fire", "codigo de confirmacion invalido o vencido");
  if (battery_ok() && battery_volts() < 5.0f) return reply(false, "pyro_fire", "conecta la bateria");
  PyroCh &p = (ch == 1) ? pyroDrogue : pyroMain;
  if (!pyro_test_fire(p))            return reply(false, "pyro_fire", "canal ocupado");
  fireCh = &p; firePh = 1;
  JsonDocument d; d["ok"] = 1; d["c"] = "pyro_fire"; d["ch"] = ch; d["ev"] = "en_on";
  d["enMs"] = PYRO_EN_LEAD_MS; d["pulseMs"] = PYRO_PULSE_MS;
  sendDoc(d);
}

static void cmdRecList() {
  JsonDocument d; d["ok"] = 1; d["c"] = "rec_list";
  JsonArray a = d["rec"].to<JsonArray>();
  for (uint16_t p = 0; p < REC_MAX_PAGES; p++) {
    FlightRecord r;
    if (!flash_record_read(p, r)) continue;
    JsonObject o = a.add<JsonObject>();
    o["vuelo"] = r.flight_num; o["fase"] = r.phase; o["t"] = r.t_ms;
    o["alt"] = r.max_alt_m; o["vel"] = r.max_vel_ms; o["acc"] = r.max_acc_ms2;
  }
  sendDoc(d);
}

static void handle(char *s) {
  JsonDocument in;
  if (deserializeJson(in, s)) return reply(false, "?", "JSON invalido");
  const char *c = in["c"] | "";
  if      (!strcmp(c, "hello"))        cmdHello();
  else if (!strcmp(c, "cfg_get"))      cmdCfgGet();
  else if (!strcmp(c, "cfg_set"))      cmdCfgSet(in);
  else if (!strcmp(c, "cfg_save"))     cmdCfgSave();
  else if (!strcmp(c, "cfg_defaults")) { config_defaults(); kalman_init(); reply(true, c, "falta cfg_save para guardarlos"); }
  else if (!strcmp(c, "test"))         cmdTest(in);
  else if (!strcmp(c, "stream"))       { streamHz = constrain((int)(in["hz"] | 0), 0, 50); reply(true, c); }
  else if (!strcmp(c, "cal"))          { if (!strcmp(in["s"] | "", "imu")) cmdCalImu(); else reply(false, c, "solo imu"); }
  else if (!strcmp(c, "cont"))         cmdCont();
  else if (!strcmp(c, "out")) {
    const char *o = in["o"] | "";
    if (!strcmp(o, "buzz"))  beep(1000, 200);
    if (!strcmp(o, "led"))   { setLED(255, 255, 255); delay(300); setLED(COL_USB); }
    if (!strcmp(o, "servo")) servo_test();
    reply(true, c);
  }
  else if (!strcmp(c, "confirm")) {
    confirmCode = 1000 + (uint16_t)random(9000); confirmMs = millis();
    JsonDocument d; d["ok"] = 1; d["c"] = c; d["code"] = confirmCode; d["validMs"] = 10000; sendDoc(d);
  }
  else if (!strcmp(c, "pyro_fire"))    cmdPyroFire(in);
  else if (!strcmp(c, "rec_list"))     cmdRecList();
  else if (!strcmp(c, "rec_erase"))    { if (!codeOk(in)) reply(false, c, "codigo invalido"); else reply(flash_records_erase(), c); }
  else if (!strcmp(c, "reboot"))       { reply(true, c); delay(50); NVIC_SystemReset(); }
  else reply(false, c, "comando desconocido");
}

void usbcmd_update(uint32_t now) {
  if (!usb_present()) NVIC_SystemReset();      // al desconectar arranca en modo Vuelo

  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') {
      if (lineLen) { line[lineLen] = 0; handle(line); lineLen = 0; }
    } else if (lineLen < sizeof(line) - 1) line[lineLen++] = ch;
  }

#ifdef BARO_NO_BLOQUEANTE
  baro_service();
#endif

  // Sensores para Testeo: IMU + Mahony a 100 Hz (mini cohete), barómetro a 5 Hz
  if (now - lastImu >= 10) {
    lastImu = now;
    ImuSample s; imu_read(s);
    MahonyUpdate(s.gx, s.gy, s.gz, s.ax, s.ay, s.az);
    if (streamHz && now - lastStream >= 1000UL / streamHz) {
      lastStream = now;
      if (now - lastBaro >= 200) { lastBaro = now; lastPress = baro_pressure_now(); }
      float mx = 0, my = 0, mz = 0; mag_read(mx, my, mz);
      JsonDocument d;
      d["t"] = now;
      JsonArray q = d["q"].to<JsonArray>(); q.add(q0); q.add(q1); q.add(q2); q.add(q3);
      JsonArray a = d["a"].to<JsonArray>(); a.add(s.ax); a.add(s.ay); a.add(s.az);
      JsonArray g = d["g"].to<JsonArray>(); g.add(s.gx); g.add(s.gy); g.add(s.gz);
      JsonArray m = d["m"].to<JsonArray>(); m.add(mx); m.add(my); m.add(mz);
      d["p"] = lastPress; d["vb"] = battery_volts(); d["ib"] = battery_amps(); d["pct"] = battery_pct();
      d["c1"] = contDrogueV; d["c2"] = contMainV; d["cont"] = pyro_bits_cont();
      // GPS que manda el G071 a 10 Hz: lat/lon en 1e-7 grados, altura en mm
      const GpsMsg &gp = link_gps();
      JsonObject G = d["gps"].to<JsonObject>();
      G["la"] = gp.lat; G["lo"] = gp.lon; G["h"] = gp.alt_mm; G["v"] = gp.speed_mms;
      G["n"] = gp.sats; G["st"] = gp.status; G["age"] = link_gps_age();
      sendDoc(d);
    }
  }

  // Avisos de la secuencia del disparo de prueba
  if (fireCh && fireCh->phase != firePh) {
    firePh = fireCh->phase;
    JsonDocument d; d["c"] = "pyro_fire"; d["ch"] = (fireCh == &pyroDrogue) ? 1 : 2;
    d["ev"] = firePh == 2 ? "fire_on" : "fire_off";
    sendDoc(d);
    if (firePh == 0) fireCh = nullptr;
  }
}
