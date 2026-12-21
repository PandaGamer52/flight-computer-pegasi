#include "sdlog.h"
#include "pins.h"
#include <SPI.h>
#include <SdFat.h>

static constexpr uint32_t LOG_INACTIVITY_MS = 3000;   // igual que LAZARUS

static SdFat32 sd;
static File32  logFile;
static bool    ok = false, closed = false;
static int16_t logNum = -1;
static uint8_t flushCounter = 0, maxState = 0;
static uint32_t lastWrittenTms = 0xFFFFFFFF, lastPktMs = 0;

bool sdlog_begin() {
  // el SPI ya lo inició radio_begin() con los pines PA1/PA6/PA7
  SdSpiConfig sdConfig(PIN_SD_CS, SHARED_SPI, SD_SCK_MHZ(24), &SPI);
  if (!sd.begin(sdConfig)) {
    for (int i = 0; i < 6; i++) { digitalWrite(PIN_TELEM_LED, HIGH); delay(200); digitalWrite(PIN_TELEM_LED, LOW); delay(200); }
    return false;
  }
  char name[16];
  uint16_t n = 0;
  do { snprintf(name, sizeof(name), "log%03u.csv", n++); } while (sd.exists(name) && n < 1000);

  logNum = (int16_t)(n - 1);
  logFile = sd.open(name, O_WRITE | O_CREAT);
  if (!logFile) return false;
  logFile.preAllocate(4UL * 1024 * 1024);
  logFile.println("t_ms,state,q0,q1,q2,q3,ax_g,gx_rads,alt_m,vel_ms,lat,lon,alt_gps_mm,speed_mms,sats,"
                  "vbat,ibat,bat_pct,cont1,cont2,pyro,flags");
  logFile.sync();
  ok = true;
  return true;
}

void sdlog_close() {
  if (closed || !logFile.isOpen()) return;
  logFile.sync();
  logFile.truncate();
  logFile.close();
  closed = true;
  for (int i = 0; i < 10; i++) { digitalWrite(PIN_TELEM_LED, HIGH); delay(150); digitalWrite(PIN_TELEM_LED, LOW); delay(150); }
}

static uint8_t contCode(uint8_t c, uint8_t ch) {   // 1 = ok, 0 = abierto, 2 = sin leer/duda
  uint8_t okBit = ch ? 0x04 : 0x01, openBit = ch ? 0x08 : 0x02;
  return (c & okBit) ? 1 : (c & openBit) ? 0 : 2;
}

void sdlog_write(const FlightPacketV2 &p) {
  lastPktMs = millis();
  if (p.state > maxState) maxState = p.state;
  if (closed || !logFile.isOpen() || p.t_ms == lastWrittenTms) return;
  lastWrittenTms = p.t_ms;

  logFile.print(p.t_ms);               logFile.print(',');
  logFile.print(p.state);              logFile.print(',');
  logFile.print(p.q0_s / 32000.0f, 5); logFile.print(',');
  logFile.print(p.q1_s / 32000.0f, 5); logFile.print(',');
  logFile.print(p.q2_s / 32000.0f, 5); logFile.print(',');
  logFile.print(p.q3_s / 32000.0f, 5); logFile.print(',');
  logFile.print(p.ax_g100 / 100.0f, 3); logFile.print(',');
  logFile.print(p.gx100 / 100.0f, 3);  logFile.print(',');
  logFile.print(p.alt_m, 2);           logFile.print(',');
  logFile.print(p.vel_ms, 3);          logFile.print(',');
  logFile.print(p.lat);                logFile.print(',');
  logFile.print(p.lon);                logFile.print(',');
  logFile.print(p.alt_gps_mm);         logFile.print(',');
  logFile.print(p.speed_mms);          logFile.print(',');
  logFile.print(p.sats);               logFile.print(',');
  logFile.print(p.vbat_cV / 100.0f, 2); logFile.print(',');
  logFile.print(p.ibat_mA);            logFile.print(',');
  logFile.print(p.bat_pct);            logFile.print(',');
  logFile.print(contCode(p.cont, 0));  logFile.print(',');
  logFile.print(contCode(p.cont, 1));  logFile.print(',');
  logFile.print(p.pyro);               logFile.print(',');
  logFile.println(p.flags);

  if (++flushCounter >= 100) { flushCounter = 0; logFile.sync(); }
  if (p.state == 6) sdlog_close();     // TOUCHDOWN
}

void sdlog_update(uint32_t now) {
  if (closed || maxState < 2 || lastPktMs == 0) return;
  if (now - lastPktMs > LOG_INACTIVITY_MS) sdlog_close();
}

bool sdlog_ok()   { return ok; }
bool sdlog_open() { return ok && !closed && logFile.isOpen(); }

// Tamaño de la tarjeta en MB. Es instantáneo; antes se contaba el espacio libre
// con freeClusterCount(), que en una tarjeta grande tarda varios segundos y el
// F405 se cansaba de esperar ("el G071 no contesto").
int32_t sdlog_size_mb() {
  if (!ok) return -1;
  return (int32_t)(sd.card()->sectorCount() / 2048UL);
}
int32_t sdlog_log_num() { return logNum; }
