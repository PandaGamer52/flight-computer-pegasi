#include "gps.h"
#include "pins.h"
#include <SparkFun_u-blox_GNSS_Arduino_Library.h>

static GoloSerial     SerialGPS(PIN_GPS_RX_UART, PIN_GPS_TX_UART);
static SFE_UBLOX_GNSS myGNSS;
static GpsMsg  gps = {};
static bool    ok = false, fix = false;
static uint32_t lastPvtMs = 0;

static void onPVT(UBX_NAV_PVT_data_t *p) {
  gps.lat       = p->lat;
  gps.lon       = p->lon;
  gps.alt_mm    = p->hMSL;
  gps.speed_mms = (uint16_t)constrain(p->gSpeed, 0, 65535);
  gps.sats      = p->numSV;
  fix = (p->fixType >= 3) && p->flags.bits.gnssFixOK;
  lastPvtMs = millis();
}

static bool connect(uint32_t baud) {
  SerialGPS.begin(baud);
  return myGNSS.begin(SerialGPS);
}

bool gps_begin() {
  pinMode(PIN_GPS_RST, OUTPUT);
  digitalWrite(PIN_GPS_RST, HIGH);
  delay(200);

  if (connect(9600)) {
    myGNSS.setSerialRate(115200);
    delay(100);
    SerialGPS.end();
    ok = connect(115200);
  } else {
    SerialGPS.end();
    ok = connect(115200);
  }
  if (!ok) {
    // antes se quedaba en while(true); ahora avisa y la radio sigue funcionando
    for (int i = 0; i < 10; i++) { digitalWrite(PIN_TELEM_LED, HIGH); delay(100); digitalWrite(PIN_TELEM_LED, LOW); delay(100); }
    return false;
  }
  myGNSS.setMeasurementRate(25);
  myGNSS.setPortOutput(COM_PORT_UART1, COM_TYPE_UBX);
  myGNSS.setDynamicModel(DYN_MODEL_AIRBORNE4g);
  myGNSS.setAutoPVTcallbackPtr(&onPVT);
  return true;
}

void gps_update(uint32_t now) {
  if (!ok) return;
  myGNSS.checkUblox();
  myGNSS.checkCallbacks();
  if (fix && now - lastPvtMs > 2000) fix = false;   // sin PVT en 2 s = sin fix
}

bool gps_ok()  { return ok; }
bool gps_fix() { return fix; }
const GpsMsg &gps_data() { return gps; }
