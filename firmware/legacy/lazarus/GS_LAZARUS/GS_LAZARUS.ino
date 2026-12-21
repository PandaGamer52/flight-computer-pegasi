#include <SPI.h>
#include <RadioLib.h>
#include <Adafruit_NeoPixel.h>
#include <SparkFun_u-blox_GNSS_Arduino_Library.h>

#define LORA_CS     PB0
#define LORA_RST    PC5
#define LORA_DIO0   PC4
#define BUZZER_PIN  PB4
#define LED_STATUS  PC12

#define SPI_SCK     PA5
#define SPI_MISO    PA6
#define SPI_MOSI    PA7

#define GPS_TX  PA9
#define GPS_RX  PA10

constexpr float LORA_FREQ_MHZ = 916.0f;

HardwareSerial SerialGPS(GPS_RX, GPS_TX);
SFE_UBLOX_GNSS gsGNSS;
static int32_t gs_lat  = 0;
static int32_t gs_lon  = 0;
static uint8_t gs_sats = 0;
static bool    gpsOk   = false;

SX1276            radio = new Module(LORA_CS, LORA_DIO0, LORA_RST, RADIOLIB_NC);
Adafruit_NeoPixel led(1, LED_STATUS, NEO_GRB + NEO_KHZ800);

struct __attribute__((packed)) FlightPacket {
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
};
static_assert(sizeof(FlightPacket) == 40, "FlightPacket debe ser 40 bytes");

const char* STATE_NAMES[] = {
  "CALIBRATING","READY","THRUSTING",
  "COASTING","DROGUE","MAIN","TOUCHDOWN"
};

const uint8_t STATE_COL[][3] = {
  {  0,   0,  80},
  {255,  20, 147},
  {255,  50,   0},
  {255, 200,   0},
  {  0, 255,   0},
  {  0, 200, 255},
  {255, 255, 255},
};

volatile bool rxDoneFlag = false;
void onRxDone() { rxDoneFlag = true; }

void setLED(uint8_t r, uint8_t g, uint8_t b) {
  led.setPixelColor(0, led.Color(r, g, b));
  led.show();
}

int tempo     = 108;
int wholenote = (60000 * 4) / tempo;
int melody[]  = { 466,8, 466,8, 466,8, 698,2, 1047,2 };
int notes     = sizeof(melody) / sizeof(melody[0]) / 2;

void playStarWars() {
  for (int i = 0; i < notes * 2; i += 2) {
    int dur = wholenote / melody[i + 1];
    setLED(random(255), random(255), random(255));
    tone(BUZZER_PIN, melody[i], dur * 0.9);
    delay(dur);
    noTone(BUZZER_PIN);
  }
}

void setup() {
  Serial.begin(115200);
  {
    uint32_t t0 = millis();
    while (!Serial && (millis() - t0) < 3000) {}
  }
  delay(300);

  pinMode(BUZZER_PIN, OUTPUT);

  led.begin();
  led.setBrightness(120);
  setLED(255, 0, 0);

  SPI.setSCLK(SPI_SCK);
  SPI.setMISO(SPI_MISO);
  SPI.setMOSI(SPI_MOSI);
  SPI.begin();

  int st = radio.begin(LORA_FREQ_MHZ, 250.0, 7, 5, RADIOLIB_SX127X_SYNC_WORD, 20, 8);
  if (st != RADIOLIB_ERR_NONE) {
    Serial.print("[ERROR] LoRa "); Serial.println(st);
    while (true) { setLED(255, 0, 0); delay(120); setLED(0, 0, 0); delay(120); }
  }

  radio.setPacketReceivedAction(onRxDone);
  radio.startReceive();

  SerialGPS.begin(9600);
  if (!gsGNSS.begin(SerialGPS)) {
    SerialGPS.end();
    SerialGPS.begin(115200);
    if (!gsGNSS.begin(SerialGPS)) {
      Serial.println("[WARN] GPS GS no detectado");
      gpsOk = false;
    } else {
      gpsOk = true;
    }
  } else {
    gsGNSS.setSerialRate(115200);
    delay(100);
    SerialGPS.end();
    SerialGPS.begin(115200);
    if (gsGNSS.begin(SerialGPS)) {
      gpsOk = true;
    } else {
      gpsOk = false;
      Serial.println("[WARN] GPS GS perdido tras cambio baud");
    }
  }
  if (gpsOk) {
    gsGNSS.setMeasurementRate(1000);
    gsGNSS.setNavigationFrequency(1);
    gsGNSS.setAutoPVT(true);
    Serial.println("[OK] GPS GS detectado");
  }

  setLED(STATE_COL[0][0], STATE_COL[0][1], STATE_COL[0][2]);

  Serial.println("t_ms,state,state_name,q0,q1,q2,q3,ax_g,gx_rads,alt_m,vel_ms,lat,lon,alt_gps_mm,speed_mms,sats,rssi,snr,gs_lat,gs_lon,gs_sats");
  Serial.println("Listo.");
}

void loop() {
  if (gpsOk) {
    gsGNSS.checkUblox();
    if (gsGNSS.getPVT()) {
      gs_lat  = gsGNSS.getLatitude();
      gs_lon  = gsGNSS.getLongitude();
      gs_sats = gsGNSS.getSIV();
    }
  }

  if (!rxDoneFlag) return;
  rxDoneFlag = false;

  uint8_t buf[sizeof(FlightPacket)];
  int state = radio.readData(buf, sizeof(FlightPacket));
  radio.startReceive();

  if (state != RADIOLIB_ERR_NONE) return;

  FlightPacket pkt;
  memcpy(&pkt, buf, sizeof(FlightPacket));

  float rssi = radio.getRSSI();
  float snr  = radio.getSNR();

  const char* sname = (pkt.state <= 6) ? STATE_NAMES[pkt.state] : "UNKNOWN";
  if (pkt.state <= 6) setLED(STATE_COL[pkt.state][0], STATE_COL[pkt.state][1], STATE_COL[pkt.state][2]);

  Serial.print(pkt.t_ms);                 Serial.print(',');
  Serial.print(pkt.state);                Serial.print(',');
  Serial.print(sname);                    Serial.print(',');
  Serial.print(pkt.q0_s / 32000.0f, 5);   Serial.print(',');
  Serial.print(pkt.q1_s / 32000.0f, 5);   Serial.print(',');
  Serial.print(pkt.q2_s / 32000.0f, 5);   Serial.print(',');
  Serial.print(pkt.q3_s / 32000.0f, 5);   Serial.print(',');
  Serial.print(pkt.ax_g100 / 100.0f, 3);  Serial.print(',');
  Serial.print(pkt.gx100   / 100.0f, 3);  Serial.print(',');
  Serial.print(pkt.alt_m, 2);             Serial.print(',');
  Serial.print(pkt.vel_ms, 3);            Serial.print(',');
  Serial.print(pkt.lat);                  Serial.print(',');
  Serial.print(pkt.lon);                  Serial.print(',');
  Serial.print(pkt.alt_gps_mm);           Serial.print(',');
  Serial.print(pkt.speed_mms);            Serial.print(',');
  Serial.print(pkt.sats);                 Serial.print(',');
  Serial.print(rssi, 1);                  Serial.print(',');
  Serial.print(snr, 1);                   Serial.print(',');
  Serial.print(gs_lat);                   Serial.print(',');
  Serial.print(gs_lon);                   Serial.print(',');
  Serial.println(gs_sats);
}