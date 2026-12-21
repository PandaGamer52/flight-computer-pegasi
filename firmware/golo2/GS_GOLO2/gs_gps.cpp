#include "gs_gps.h"
#include "pins.h"
#include "golo_protocol.h"
#include <SparkFun_u-blox_GNSS_Arduino_Library.h>

static GoloSerial     SerialGPS(PIN_GPS_RX, PIN_GPS_TX);
static SFE_UBLOX_GNSS gsGNSS;
static GsGps gps = {};
static bool ok = false;

void gs_gps_begin() {
  SerialGPS.begin(9600);
  if (!gsGNSS.begin(SerialGPS)) {
    SerialGPS.end();
    SerialGPS.begin(115200);
    ok = gsGNSS.begin(SerialGPS);
    if (!ok) Serial.println("[WARN] GPS GS no detectado");
  } else {
    gsGNSS.setSerialRate(115200);
    delay(100);
    SerialGPS.end();
    SerialGPS.begin(115200);
    ok = gsGNSS.begin(SerialGPS);
  }
  if (!ok) return;
  gsGNSS.setMeasurementRate(1000);   // 1 Hz: la estación no se mueve
  gsGNSS.setNavigationFrequency(1);
  gsGNSS.setAutoPVT(true);
}

void gs_gps_update() {
  if (!ok) return;
  gsGNSS.checkUblox();
  if (gsGNSS.getPVT(0)) {            // solo actualiza cuando llegó un PVT nuevo, sin esperar
    gps.lat  = gsGNSS.getLatitude(0);
    gps.lon  = gsGNSS.getLongitude(0);
    gps.sats = gsGNSS.getSIV(0);
  }
}

const GsGps &gs_gps_data() { return gps; }
