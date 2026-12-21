#pragma once
// Protocolo compartido F405 <-> G071 <-> estación terrena.
// Este archivo debe ser IDÉNTICO en F405_GOLO2, G071_GOLO2 y GS_GOLO2.
#include <Arduino.h>

// El core STM32 3.x renombró HardwareSerial a Uart; así compila con 2.x y 3.x
#if defined(STM32_CORE_VERSION_MAJOR) && (STM32_CORE_VERSION_MAJOR >= 3)
typedef Uart GoloSerial;
#else
typedef HardwareSerial GoloSerial;
#endif

// Trama UART (460800): 0xAA 0x55 len tipo payload[len-1] crc8(tipo+payload)
#define LINK_SYNC1   0xAA
#define LINK_SYNC2   0x55
#define LINK_BAUD    460800

enum LinkType : uint8_t {
  MSG_TELEM = 0x01,   // F405 -> G071  F405Telem
  MSG_CMD   = 0x02,   // F405 -> G071  LinkCmd
  MSG_GPS   = 0x81,   // G071 -> F405  GpsMsg
  MSG_RESP  = 0x82,   // G071 -> F405  LinkResp
};

enum LinkCmdId : uint8_t {
  CMD_TEST_SD = 1, CMD_TEST_RADIO = 2, CMD_TEST_GPS = 3, CMD_RADIO_CFG = 4,
};

// Bits de G071Status
#define G071_SD_OK     0x01
#define G071_GPS_OK    0x02
#define G071_GPS_FIX   0x04
#define G071_RADIO_OK  0x08
#define G071_LOG_OPEN  0x10

struct __attribute__((packed)) F405Telem {
  uint32_t t_ms;
  uint8_t  state;
  int16_t  q0_s, q1_s, q2_s, q3_s;   // x32000
  int16_t  ax_g100;
  int16_t  gx100;
  float    alt_m;
  float    vel_ms;
  uint16_t vbat_cV;
  int16_t  ibat_mA;
  uint8_t  bat_pct;
  uint8_t  cont;                     // bit0 c1 ok, bit1 c1 abierto, bit2 c2 ok, bit3 c2 abierto
  uint8_t  pyro;                     // bit0 EN, bit1 fire1, bit2 fire2, bit3 fired1, bit4 fired2, bit5 armado
  uint8_t  flags;                    // bit0 USB, bit1 batería baja, bit2 banco
};

struct __attribute__((packed)) GpsMsg {
  int32_t  lat, lon;                 // 1e-7 grados
  int32_t  alt_mm;
  uint16_t speed_mms;
  uint8_t  sats;
  uint8_t  status;                   // G071Status
};

struct __attribute__((packed)) LinkCmd {
  uint8_t  cmd;
  float    mhz, bw;                  // solo CMD_RADIO_CFG
  uint8_t  sf, cr;
  int8_t   power;
  uint16_t txIntervalMs;
};

struct __attribute__((packed)) LinkResp {
  uint8_t  cmd;
  uint8_t  ok;
  int32_t  v1;                       // SD: MB libres · radio: código RadioLib · GPS: sats
  int32_t  v2;                       // GPS: fix
  uint8_t  status;
};

// Paquete LoRa G071 -> estación terrena (49 B). Los primeros 40 B son el
// FlightPacket de LAZARUS, así una estación vieja sigue leyendo lo básico.
struct __attribute__((packed)) FlightPacketV2 {
  uint32_t t_ms;
  uint8_t  state;
  int16_t  q0_s, q1_s, q2_s, q3_s;
  int16_t  ax_g100;
  int16_t  gx100;
  float    alt_m;
  float    vel_ms;
  int32_t  lat;
  int32_t  lon;
  int32_t  alt_gps_mm;
  uint16_t speed_mms;
  uint8_t  sats;
  // nuevo en Golo 2
  uint16_t vbat_cV;
  int16_t  ibat_mA;
  uint8_t  bat_pct;
  uint8_t  cont;
  uint8_t  pyro;
  uint8_t  flags;                    // bits F405 (0..2) + G071Status << 3 sin LOG_OPEN
  uint8_t  pkt_ver;                  // = 2
};
static_assert(sizeof(FlightPacketV2) == 49, "FlightPacketV2 debe medir 49 B");

static inline uint8_t golo_crc8(const uint8_t *data, uint8_t len) {
  uint8_t crc = 0x00;
  while (len--) {
    crc ^= *data++;
    for (uint8_t i = 0; i < 8; i++) crc = (crc & 0x80) ? (crc << 1) ^ 0x07 : (crc << 1);
  }
  return crc;
}

// Parser de tramas; feed() regresa true cuando hay una trama completa y válida.
struct LinkParser {
  enum : uint8_t { W_SYNC1, W_SYNC2, W_LEN, W_BODY, W_CRC } st = W_SYNC1;
  uint8_t len = 0, idx = 0;
  uint8_t buf[64];
  bool feed(uint8_t b) {
    switch (st) {
      case W_SYNC1: if (b == LINK_SYNC1) st = W_SYNC2; break;
      case W_SYNC2: st = (b == LINK_SYNC2) ? W_LEN : W_SYNC1; break;
      case W_LEN:   if (b >= 1 && b <= sizeof(buf)) { len = b; idx = 0; st = W_BODY; } else st = W_SYNC1; break;
      case W_BODY:  buf[idx++] = b; if (idx >= len) st = W_CRC; break;
      case W_CRC:   st = W_SYNC1; return b == golo_crc8(buf, len);
    }
    return false;
  }
  uint8_t type() const { return buf[0]; }
  const uint8_t *payload() const { return buf + 1; }
  uint8_t payloadLen() const { return len - 1; }
};

static inline void link_send_frame(Stream &port, uint8_t type, const void *p, uint8_t n) {
  uint8_t out[70];
  out[0] = LINK_SYNC1; out[1] = LINK_SYNC2; out[2] = n + 1; out[3] = type;
  memcpy(out + 4, p, n);
  out[4 + n] = golo_crc8(out + 3, n + 1);
  port.write(out, n + 5);
}
