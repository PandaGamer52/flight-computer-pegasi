#include "link.h"
#include "pins.h"
#include "radio.h"
#include "gps.h"
#include "sdlog.h"

static GoloSerial SerialF405(PIN_F405_RX, PIN_F405_TX);
static LinkParser parser;
static FlightPacketV2 pkt = {};
static uint32_t lastGpsTxMs = 0;

void link_begin() {
  SerialF405.begin(LINK_BAUD);
  pkt.pkt_ver = 2;
}

uint8_t link_status() {
  uint8_t s = 0;
  if (sdlog_ok())   s |= G071_SD_OK;
  if (gps_ok())     s |= G071_GPS_OK;
  if (gps_fix())    s |= G071_GPS_FIX;
  if (radio_ok())   s |= G071_RADIO_OK;
  if (sdlog_open()) s |= G071_LOG_OPEN;
  return s;
}

static void onTelem(const F405Telem &t) {
  const GpsMsg &g = gps_data();
  pkt.t_ms = t.t_ms;   pkt.state = t.state;
  pkt.q0_s = t.q0_s;   pkt.q1_s = t.q1_s; pkt.q2_s = t.q2_s; pkt.q3_s = t.q3_s;
  pkt.ax_g100 = t.ax_g100; pkt.gx100 = t.gx100;
  pkt.alt_m = t.alt_m; pkt.vel_ms = t.vel_ms;
  pkt.lat = g.lat;     pkt.lon = g.lon;   pkt.alt_gps_mm = g.alt_mm;
  pkt.speed_mms = g.speed_mms; pkt.sats = g.sats;
  pkt.vbat_cV = t.vbat_cV; pkt.ibat_mA = t.ibat_mA; pkt.bat_pct = t.bat_pct;
  pkt.cont = t.cont;   pkt.pyro = t.pyro;
  pkt.flags = (t.flags & 0x07) | ((link_status() & 0x0F) << 3);
  pkt.pkt_ver = 2;
  radio_set_packet(pkt);
  sdlog_write(pkt);
}

static void onCmd(const LinkCmd &c) {
  LinkResp r = {};
  r.cmd = c.cmd;
  switch (c.cmd) {
    case CMD_TEST_SD:    r.v1 = sdlog_size_mb(); r.v2 = sdlog_log_num(); r.ok = sdlog_ok(); break;
    case CMD_TEST_RADIO: r.v1 = radio_status();  r.v2 = (int32_t)radio_noise_rssi(); r.ok = radio_ok(); break;
    case CMD_TEST_GPS:   r.v1 = gps_data().sats; r.v2 = gps_fix(); r.ok = gps_ok(); break;
    case CMD_RADIO_CFG:  r.ok = radio_apply(c); r.v1 = radio_status(); break;
    default:             r.ok = 0; break;
  }
  r.status = link_status();
  link_send_frame(SerialF405, MSG_RESP, &r, sizeof(r));
}

void link_update(uint32_t now) {
  while (SerialF405.available()) {
    if (!parser.feed((uint8_t)SerialF405.read())) continue;
    if (parser.type() == MSG_TELEM && parser.payloadLen() == sizeof(F405Telem)) {
      F405Telem t; memcpy(&t, parser.payload(), sizeof(t)); onTelem(t);
    } else if (parser.type() == MSG_CMD && parser.payloadLen() == sizeof(LinkCmd)) {
      LinkCmd c; memcpy(&c, parser.payload(), sizeof(c)); onCmd(c);
    }
  }
  if (now - lastGpsTxMs >= 100) {          // GPS al F405 a 10 Hz (para la UI por USB)
    lastGpsTxMs = now;
    GpsMsg g = gps_data();
    g.status = link_status();
    link_send_frame(SerialF405, MSG_GPS, &g, sizeof(g));
  }
}
