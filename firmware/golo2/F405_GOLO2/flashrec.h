#pragma once
#include <Arduino.h>

// ══════════════════════════════════════════════════════════════════
//  MEMORIA FLASH — registro de máximos (W25Q128 en SPI2), de LAZARUS
// ══════════════════════════════════════════════════════════════════
struct __attribute__((packed)) FlightRecord {
  uint32_t magic;
  uint8_t  phase;
  uint8_t  flight_num;
  uint32_t t_ms;
  float    max_alt_m;
  float    max_vel_ms;
  float    max_acc_ms2;
  uint8_t  crc;
};
static_assert(sizeof(FlightRecord) == 23, "FlightRecord size mismatch");

constexpr uint32_t REC_MAGIC     = 0x4C5A5253;
constexpr uint16_t REC_MAX_PAGES = 64;

extern bool     flashOk;
extern uint16_t flashPage;
extern uint8_t  flightNum;
extern float    max_alt, max_vel, max_acc;

void flash_boot_scan();
void flash_save_record(uint8_t phase);

// Nuevo: para el modo USB y la configuración
bool     flash_hw_ok();                         // la W25Q respondió en flash.begin()
uint32_t flash_jedec();
bool     flash_record_read(uint16_t page, FlightRecord &r);   // true si es válido
bool     flash_records_erase();                 // borra las 64 páginas de registros
bool     flash_raw_read(uint32_t addr, uint8_t *dst, uint32_t n);
bool     flash_raw_write(uint32_t addr, const uint8_t *src, uint32_t n);
bool     flash_raw_erase4k(uint32_t addr);
bool     flash_selftest();
