#include <SPI.h>
#include <RadioLib.h>
#include <SparkFun_u-blox_GNSS_Arduino_Library.h>
#include <SdFat.h>

#define SPI_SCK    PA1
#define SPI_MISO   PA6
#define SPI_MOSI   PA7
#define LORA_CS    PA0
#define LORA_RST   PA11
#define LORA_DIO0  PB0
#define TELEM_LED  PB5
#define MAXM10_RST PB8
#define SD_CS      PB1

constexpr float    LORA_FREQ_MHZ     = 916.0f;
constexpr uint32_t TX_INTERVAL_MS    = 25;
constexpr uint32_t LOG_INACTIVITY_MS = 3000;
constexpr uint32_t TX_TIMEOUT_MS     = 100;

HardwareSerial SerialF405(PB_7, PB_6);
HardwareSerial SerialGPS(PA3_ALT1, PA2_ALT1);

SX1276         radio = new Module(LORA_CS, LORA_DIO0, LORA_RST, RADIOLIB_NC);
SFE_UBLOX_GNSS myGNSS;
SdFat32        sd;
File32         logFile;

struct __attribute__((packed)) F405Payload {
  uint32_t t_ms;
  uint8_t  state;
  int16_t  q0_s, q1_s, q2_s, q3_s;
  int16_t  ax_g100;
  int16_t  gx100;
  float    alt_m;
  float    vel_ms;
};
static_assert(sizeof(F405Payload) == 25, "F405Payload size mismatch");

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

static FlightPacket currentPkt;
static bool         f405DataReady = false;
static bool         gpsDataReady  = false;
static bool         fileClosed    = false;

volatile bool txDoneFlag = false;
static bool   txBusy     = false;
static uint32_t txStartMs = 0;
static bool   ledState   = false;

static uint32_t t0       = 0;
static bool     t0Fijado = false;

static uint32_t lastPktMs = 0;
static uint8_t  maxState  = 0;

void onTxDone() { txDoneFlag = true; }

void closeLog() {
  if (fileClosed || !logFile.isOpen()) return;
  logFile.sync();
  logFile.truncate();
  logFile.close();
  fileClosed = true;
  for (int i = 0; i < 10; i++) {
    digitalWrite(TELEM_LED, HIGH); delay(150);
    digitalWrite(TELEM_LED, LOW);  delay(150);
  }
}

namespace RxParser {
  enum State : uint8_t { WAIT_AA, WAIT_55, WAIT_LEN, PAYLOAD, WAIT_CRC };
  static State   st    = WAIT_AA;
  static uint8_t rxLen = 0;
  static uint8_t rxIdx = 0;
  static uint8_t rxBuf[sizeof(F405Payload)];

  static uint8_t crc8(const uint8_t* data, uint8_t len) {
    uint8_t crc = 0x00;
    while (len--) {
      crc ^= *data++;
      for (uint8_t i = 0; i < 8; i++)
        crc = (crc & 0x80) ? (crc << 1) ^ 0x07 : (crc << 1);
    }
    return crc;
  }

  static void feed(uint8_t b) {
    switch (st) {
      case WAIT_AA:  if (b == 0xAA) st = WAIT_55;                         break;
      case WAIT_55:  st = (b == 0x55) ? WAIT_LEN : WAIT_AA;               break;
      case WAIT_LEN:
        if (b == sizeof(F405Payload)) { rxLen = b; rxIdx = 0; st = PAYLOAD; }
        else st = WAIT_AA;
        break;
      case PAYLOAD:
        rxBuf[rxIdx++] = b;
        if (rxIdx >= rxLen) st = WAIT_CRC;
        break;
      case WAIT_CRC:
        if (b == crc8(rxBuf, rxLen)) {
          F405Payload p;
          memcpy(&p, rxBuf, rxLen);
          currentPkt.t_ms    = p.t_ms;
          currentPkt.state   = p.state;
          currentPkt.q0_s    = p.q0_s;
          currentPkt.q1_s    = p.q1_s;
          currentPkt.q2_s    = p.q2_s;
          currentPkt.q3_s    = p.q3_s;
          currentPkt.ax_g100 = p.ax_g100;
          currentPkt.gx100   = p.gx100;
          currentPkt.alt_m   = p.alt_m;
          currentPkt.vel_ms  = p.vel_ms;
          f405DataReady = true;
          lastPktMs = millis();
          if (p.state > maxState) maxState = p.state;
          if (p.state == 6) closeLog();
        }
        st = WAIT_AA;
        break;
    }
  }
}

void onPVT(UBX_NAV_PVT_data_t* p) {
  if (!t0Fijado) { t0 = millis(); t0Fijado = true; }
  currentPkt.lat        = p->lat;
  currentPkt.lon        = p->lon;
  currentPkt.alt_gps_mm = p->hMSL;
  currentPkt.speed_mms  = (uint16_t)constrain(p->gSpeed, 0, 65535);
  currentPkt.sats       = p->numSV;
  gpsDataReady = true;
}

void task_rx_f405() {
  while (SerialF405.available())
    RxParser::feed((uint8_t)SerialF405.read());
}

void task_gps() {
  myGNSS.checkUblox();
  myGNSS.checkCallbacks();
}

static uint8_t  flushCounter   = 0;
static uint32_t lastWrittenTms = 0xFFFFFFFF;

void task_sd() {
  if (fileClosed)                        return;
  if (!f405DataReady)                    return;
  if (!logFile.isOpen())                 return;
  if (currentPkt.t_ms == lastWrittenTms) return;

  lastWrittenTms = currentPkt.t_ms;

  float q0f = currentPkt.q0_s / 32000.0f;
  float q1f = currentPkt.q1_s / 32000.0f;
  float q2f = currentPkt.q2_s / 32000.0f;
  float q3f = currentPkt.q3_s / 32000.0f;
  float axg = currentPkt.ax_g100 / 100.0f;
  float gxr = currentPkt.gx100   / 100.0f;

  logFile.print(currentPkt.t_ms);       logFile.print(',');
  logFile.print(currentPkt.state);      logFile.print(',');
  logFile.print(q0f, 5);                logFile.print(',');
  logFile.print(q1f, 5);                logFile.print(',');
  logFile.print(q2f, 5);               logFile.print(',');
  logFile.print(q3f, 5);                logFile.print(',');
  logFile.print(axg, 3);                logFile.print(',');
  logFile.print(gxr, 3);               logFile.print(',');
  logFile.print(currentPkt.alt_m, 2);   logFile.print(',');
  logFile.print(currentPkt.vel_ms, 3);  logFile.print(',');
  logFile.print(currentPkt.lat);        logFile.print(',');
  logFile.print(currentPkt.lon);        logFile.print(',');
  logFile.print(currentPkt.alt_gps_mm); logFile.print(',');
  logFile.print(currentPkt.speed_mms);  logFile.print(',');
  logFile.println(currentPkt.sats);

  if (++flushCounter >= 100) {
    flushCounter = 0;
    logFile.sync();
  }
}

void task_log_inactividad() {
  if (fileClosed || maxState < 2 || lastPktMs == 0) return;
  if (millis() - lastPktMs > LOG_INACTIVITY_MS) closeLog();
}

static uint32_t lastTxMs = 0;

void task_lora_service() {
  if (!txBusy) return;

  if (txDoneFlag || digitalRead(LORA_DIO0) == HIGH) {
    txDoneFlag = false;
    radio.finishTransmit();
    txBusy = false;
    ledState = !ledState;
    digitalWrite(TELEM_LED, ledState);
  }
  else if ((millis() - txStartMs) > TX_TIMEOUT_MS) {
    radio.finishTransmit();
    txBusy = false;
    digitalWrite(TELEM_LED, HIGH);
  }
}

void task_lora_send() {
  if (txBusy)         return;
  if (!f405DataReady) return;
  uint32_t now = millis();
  if ((now - lastTxMs) < TX_INTERVAL_MS) return;

  txDoneFlag = false;
  int state = radio.startTransmit(
    reinterpret_cast<uint8_t*>(&currentPkt),
    sizeof(FlightPacket)
  );
  if (state == RADIOLIB_ERR_NONE) {
    txBusy    = true;
    txStartMs = now;
    lastTxMs  = now;
  }
}

void setup() {
  pinMode(TELEM_LED, OUTPUT); digitalWrite(TELEM_LED, LOW);
  pinMode(LORA_DIO0, INPUT);

  for (int i = 0; i < 6; i++) {
    digitalWrite(TELEM_LED, i & 1); delay(80);
  }
  digitalWrite(TELEM_LED, LOW);

  SerialF405.begin(460800);

  SPI.setMOSI(SPI_MOSI);
  SPI.setMISO(SPI_MISO);
  SPI.setSCLK(SPI_SCK);
  SPI.begin();

  int loraState = radio.begin(LORA_FREQ_MHZ, 250.0, 7, 5, RADIOLIB_SX127X_SYNC_WORD, 20, 8);
  if (loraState != RADIOLIB_ERR_NONE) {
    while (true) { digitalWrite(TELEM_LED, HIGH); delay(50); digitalWrite(TELEM_LED, LOW); delay(50); }
  }
  radio.setPacketSentAction(onTxDone);

  SdSpiConfig sdConfig(SD_CS, SHARED_SPI, SD_SCK_MHZ(24), &SPI);
  if (!sd.begin(sdConfig)) {
    while (true) { digitalWrite(TELEM_LED, HIGH); delay(200); digitalWrite(TELEM_LED, LOW); delay(200); }
  }

  char filename[16];
  uint8_t fileIndex = 0;
  do {
    snprintf(filename, sizeof(filename), "log%03d.csv", fileIndex++);
  } while (sd.exists(filename));

  logFile = sd.open(filename, O_WRITE | O_CREAT);
  if (!logFile) {
    while (true) { digitalWrite(TELEM_LED, HIGH); delay(200); digitalWrite(TELEM_LED, LOW); delay(200); }
  }
  logFile.preAllocate(4UL * 1024 * 1024);
  logFile.println("t_ms,state,q0,q1,q2,q3,ax_g,gx_rads,alt_m,vel_ms,lat,lon,alt_gps_mm,speed_mms,sats");
  logFile.sync();

  pinMode(MAXM10_RST, OUTPUT);
  digitalWrite(MAXM10_RST, HIGH);
  delay(200);

  SerialGPS.begin(9600);
  if (!myGNSS.begin(SerialGPS)) {
    SerialGPS.end();
    SerialGPS.begin(115200);
    if (!myGNSS.begin(SerialGPS)) {
      while (true) { digitalWrite(TELEM_LED, HIGH); delay(100); digitalWrite(TELEM_LED, LOW); delay(100); }
    }
  } else {
    myGNSS.setSerialRate(115200);
    delay(100);
    SerialGPS.end();
    SerialGPS.begin(115200);
    if (!myGNSS.begin(SerialGPS)) {
      while (true) { digitalWrite(TELEM_LED, HIGH); delay(100); digitalWrite(TELEM_LED, LOW); delay(100); }
    }
  }

  myGNSS.setMeasurementRate(25);
  myGNSS.setPortOutput(COM_PORT_UART1, COM_TYPE_UBX);
  myGNSS.setDynamicModel(DYN_MODEL_AIRBORNE4g);
  myGNSS.setAutoPVTcallbackPtr(&onPVT);

  memset(&currentPkt, 0, sizeof(currentPkt));
}

void loop() {
  task_rx_f405();
  task_gps();
  task_sd();
  task_log_inactividad();
  task_lora_service();
  task_lora_send();
}