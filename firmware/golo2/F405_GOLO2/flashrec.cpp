#include "flashrec.h"
#include "pins.h"
#include "golo_protocol.h"
#include <SPI.h>
#include <Adafruit_SPIFlash.h>

SPIClass SPI_2(FLASH_MOSI, FLASH_MISO, FLASH_SCK);
Adafruit_FlashTransport_SPI flashTransport(FLASH_CS, SPI_2);
Adafruit_SPIFlash flash(&flashTransport);

bool     flashOk    = false;
uint16_t flashPage  = 0;
uint8_t  flightNum  = 0;

float max_alt = 0.0f;
float max_vel = 0.0f;
float max_acc = 0.0f;

static bool flashHw = false, flashBegun = false;

static uint8_t crc8(const uint8_t* data, uint8_t len) { return golo_crc8(data, len); }

bool page_is_free(const uint8_t* buf) {
  for (uint8_t i = 0; i < 8; i++)
    if (buf[i] != 0xFF) return false;
  return true;
}

static bool flash_start() {
  if (!flashBegun) { flashBegun = true; flashHw = flash.begin(); }
  return flashHw;
}

void flash_boot_scan() {
  if (!flash_start()) {
    Serial.println("WARN: flash no detectada");
    tone(BUZZER_PIN, 300, 500);
    return;
  }
  flashOk = true;
  uint8_t buf[sizeof(FlightRecord)];
  uint8_t lastFlight = 0;
  flashPage = REC_MAX_PAGES;
  for (uint16_t p = 0; p < REC_MAX_PAGES; p++) {
    flash.readBuffer(p * 256UL, buf, sizeof(buf));
    if (page_is_free(buf)) { flashPage = p; break; }
    FlightRecord r;
    memcpy(&r, buf, sizeof(r));
    if (r.magic == REC_MAGIC && r.crc == crc8((uint8_t*)&r, sizeof(r) - 1)) {
      if (r.flight_num > lastFlight) lastFlight = r.flight_num;
      Serial.print("REC vuelo "); Serial.print(r.flight_num);
      Serial.print(" fase ");     Serial.print(r.phase);
      Serial.print(" t=");        Serial.print(r.t_ms);
      Serial.print(" alt=");      Serial.print(r.max_alt_m, 2);
      Serial.print(" vel=");      Serial.print(r.max_vel_ms, 2);
      Serial.print(" acc=");      Serial.println(r.max_acc_ms2, 2);
    }
  }
  flightNum = lastFlight + 1;
  if (flashPage >= REC_MAX_PAGES) {
    Serial.println("WARN: region de registros llena");
    flashOk = false;
  } else {
    Serial.print("FLASH ok, pagina "); Serial.print(flashPage);
    Serial.print(", vuelo "); Serial.println(flightNum);
  }
}

void flash_save_record(uint8_t phase) {
  if (!flashOk || flashPage >= REC_MAX_PAGES) return;
  FlightRecord r;
  r.magic       = REC_MAGIC;
  r.phase       = phase;
  r.flight_num  = flightNum;
  r.t_ms        = millis();
  r.max_alt_m   = max_alt;
  r.max_vel_ms  = max_vel;
  r.max_acc_ms2 = max_acc;
  r.crc = crc8((uint8_t*)&r, sizeof(r) - 1);
  flash.writeBuffer(flashPage * 256UL, (uint8_t*)&r, sizeof(r));
  flashPage++;
}

// ── Nuevo ──
bool     flash_hw_ok() { return flash_start(); }
uint32_t flash_jedec() { return flash_start() ? flash.getJEDECID() : 0; }

bool flash_record_read(uint16_t page, FlightRecord &r) {
  if (!flash_start() || page >= REC_MAX_PAGES) return false;
  flash.readBuffer(page * 256UL, (uint8_t*)&r, sizeof(r));
  return r.magic == REC_MAGIC && r.crc == crc8((uint8_t*)&r, sizeof(r) - 1);
}

bool flash_records_erase() {
  if (!flash_start()) return false;
  for (uint32_t s = 0; s < (REC_MAX_PAGES * 256UL) / 4096UL; s++)
    if (!flash.eraseSector(s)) return false;
  flashPage = 0; flightNum = 1; flashOk = true;
  return true;
}

bool flash_raw_read(uint32_t addr, uint8_t *dst, uint32_t n) {
  return flash_start() && flash.readBuffer(addr, dst, n) == n;
}
bool flash_raw_write(uint32_t addr, const uint8_t *src, uint32_t n) {
  return flash_start() && flash.writeBuffer(addr, src, n) == n;
}
bool flash_raw_erase4k(uint32_t addr) {
  return flash_start() && flash.eraseSector(addr / 4096UL);
}

bool flash_selftest() {
  const uint32_t A = 0x0FF000UL;              // sector de prueba, lejos de todo
  uint8_t w[64], r[64];
  for (uint8_t i = 0; i < 64; i++) w[i] = (uint8_t)(i * 37 + millis());
  if (!flash_raw_erase4k(A) || !flash_raw_write(A, w, 64) || !flash_raw_read(A, r, 64)) return false;
  return memcmp(w, r, 64) == 0;
}
