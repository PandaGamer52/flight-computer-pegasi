#include "csv_out.h"

static const char *STATE_NAMES[] = {
  "CALIBRATING", "READY", "THRUSTING", "COASTING", "DROGUE", "MAIN", "TOUCHDOWN"
};

void csv_header() {
  Serial.println("t_ms,state,state_name,q0,q1,q2,q3,ax_g,gx_rads,alt_m,vel_ms,lat,lon,alt_gps_mm,"
                 "speed_mms,sats,rssi,snr,gs_lat,gs_lon,gs_sats,vbat,ibat,bat_pct,cont1,cont2,pyro,flags");
  Serial.println("Listo.");
}

// 1 = continuidad ok, 0 = abierto, 2 = sin leer o dudoso
static uint8_t contCode(uint8_t c, uint8_t ch) {
  uint8_t okBit = ch ? 0x04 : 0x01, openBit = ch ? 0x08 : 0x02;
  return (c & okBit) ? 1 : (c & openBit) ? 0 : 2;
}

void csv_print(const RxPacket &rx, const GsGps &gs) {
  const FlightPacketV2 &p = rx.pkt;
  const char *sname = (p.state <= 6) ? STATE_NAMES[p.state] : "UNKNOWN";

  Serial.print(p.t_ms);                 Serial.print(',');
  Serial.print(p.state);                Serial.print(',');
  Serial.print(sname);                  Serial.print(',');
  Serial.print(p.q0_s / 32000.0f, 5);   Serial.print(',');
  Serial.print(p.q1_s / 32000.0f, 5);   Serial.print(',');
  Serial.print(p.q2_s / 32000.0f, 5);   Serial.print(',');
  Serial.print(p.q3_s / 32000.0f, 5);   Serial.print(',');
  Serial.print(p.ax_g100 / 100.0f, 3);  Serial.print(',');
  Serial.print(p.gx100 / 100.0f, 3);    Serial.print(',');
  Serial.print(p.alt_m, 2);             Serial.print(',');
  Serial.print(p.vel_ms, 3);            Serial.print(',');
  Serial.print(p.lat);                  Serial.print(',');
  Serial.print(p.lon);                  Serial.print(',');
  Serial.print(p.alt_gps_mm);           Serial.print(',');
  Serial.print(p.speed_mms);            Serial.print(',');
  Serial.print(p.sats);                 Serial.print(',');
  Serial.print(rx.rssi, 1);             Serial.print(',');
  Serial.print(rx.snr, 1);              Serial.print(',');
  Serial.print(gs.lat);                 Serial.print(',');
  Serial.print(gs.lon);                 Serial.print(',');
  Serial.print(gs.sats);

  if (p.pkt_ver >= 2) {
    Serial.print(',');
    Serial.print(p.vbat_cV / 100.0f, 2); Serial.print(',');
    Serial.print(p.ibat_mA);             Serial.print(',');
    Serial.print(p.bat_pct);             Serial.print(',');
    Serial.print(contCode(p.cont, 0));   Serial.print(',');
    Serial.print(contCode(p.cont, 1));   Serial.print(',');
    Serial.print(p.pyro);                Serial.print(',');
    Serial.println(p.flags);
  } else {
    Serial.println(",,,,,,,");           // paquete LAZARUS: columnas nuevas vacías
  }
}
