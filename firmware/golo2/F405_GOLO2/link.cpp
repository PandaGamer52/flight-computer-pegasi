#include "link.h"
#include "pins.h"
#include <IWatchdog.h>

GoloSerial SerialG071(G071_RX, G071_TX);
static LinkParser parser;
static GpsMsg   gps = {};
static LinkResp lastResp = {};
static bool     respNew = false;
static uint32_t lastGpsMs = 0;

void link_begin() { SerialG071.begin(LINK_BAUD); }

void link_update(uint32_t now) {
  (void)now;
  while (SerialG071.available()) {
    if (!parser.feed((uint8_t)SerialG071.read())) continue;
    if (parser.type() == MSG_GPS && parser.payloadLen() == sizeof(GpsMsg))
    { memcpy(&gps, parser.payload(), sizeof(GpsMsg)); lastGpsMs = millis(); }
    else if (parser.type() == MSG_RESP && parser.payloadLen() == sizeof(LinkResp)) {
      memcpy(&lastResp, parser.payload(), sizeof(LinkResp)); respNew = true;
    }
  }
}

void link_send_telem(const F405Telem &t) { link_send_frame(SerialG071, MSG_TELEM, &t, sizeof(t)); }
void link_send_cmd(const LinkCmd &c)     { respNew = false; link_send_frame(SerialG071, MSG_CMD, &c, sizeof(c)); }

bool link_wait_resp(uint8_t cmd, LinkResp &r, uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    link_update(millis());
    if (respNew && lastResp.cmd == cmd) { r = lastResp; respNew = false; return true; }
    IWatchdog.reload();
  }
  return false;
}

const GpsMsg &link_gps() { return gps; }
int32_t link_gps_age() { return lastGpsMs ? (int32_t)(millis() - lastGpsMs) : -1; }
