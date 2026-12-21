#include <SPI.h>
#include <MS5611.h>
#include <Adafruit_LSM6DSO32.h>
#include <BasicLinearAlgebra.h>
#include <Adafruit_NeoPixel.h>
#include <IWatchdog.h>
#include <math.h>

#define NOTE_AS3 233
#define NOTE_C4  262
#define NOTE_D4  294
#define NOTE_DS4 311
#define NOTE_E4  330
#define NOTE_F4  349
#define NOTE_G4  392

using namespace BLA;

//#define BARO_NO_BLOQUEANTE

struct Color { uint8_t r, g, b; };
constexpr Color COL_CALIBRATING = {255,   0,   0};
constexpr Color COL_READY       = {255,  20, 147};
constexpr Color COL_THRUSTING   = {255,  50,   0};
constexpr Color COL_COASTING    = {255, 200,   0};
constexpr Color COL_DROGUE      = {  0, 255,   0};
constexpr Color COL_TOUCHDOWN   = {255, 255, 255};

enum FlightState : uint8_t {
  CALIBRATING = 0, READY, THRUSTING,
  COASTING, DROGUE, MAIN_CHUTE, TOUCHDOWN
};
const char* STATE_NAMES[] = {
  "CALIBRATING","READY","THRUSTING",
  "COASTING","DROGUE","MAIN","TOUCHDOWN"
};

struct FSM_t {
  FlightState state   = CALIBRATING;
  FlightState prev    = CALIBRATING;
  uint16_t    mem[3]  = {0,0,0};
  uint32_t    thrust_t = 0;
  float old_ax=0, old_ay=0, old_az=0;
  float old_gx=0, old_gy=0, old_gz=0;
};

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

struct PyroCh {
  uint8_t  pin;
  uint32_t t0     = 0;
  bool     active = false;
  bool     fired  = false;
};

//#define BENCH_TEST

#define BARO_CS     PA4
#define IMU_CS      PC5
#define LED_PIN     PB10
#define BUZZER_PIN  PC11
#define PYRO1_PIN   PB9
#define PYRO2_PIN   PB8

HardwareSerial SerialG071(PA10, PA9);

MS5611             baro(BARO_CS, SPI);
Adafruit_LSM6DSO32 imu;
Adafruit_NeoPixel  led(1, LED_PIN, NEO_GRB + NEO_KHZ800);

FSM_t fsm;

#ifdef BENCH_TEST
  constexpr float    LIFTOFF_THRESH    = 12.0f;
  constexpr float    VEL_TOUCHDOWN     = 1.0f;
  constexpr uint32_t MIN_THRUST_APOGEE = 200;
#else
  constexpr float    LIFTOFF_THRESH    = 35.0f;
  constexpr float    VEL_TOUCHDOWN     = 3.0f;
  constexpr uint32_t MIN_THRUST_APOGEE = 1000;
#endif

constexpr float    ALLOWED_ACC_ERR  = 0.6f;
constexpr float    ALLOWED_GYRO_ERR = 10.0f;
constexpr uint16_t THRESH_CALIB     = 1000;
constexpr uint16_t THRESH_LIFTOFF   = 10;
constexpr uint16_t THRESH_COASTING  = 10;
constexpr uint16_t THRESH_APOGEE    = 30;
constexpr uint16_t THRESH_TOUCHDOWN = 100;
constexpr uint16_t MOTION_ALERT_MIN = 50;

constexpr float DT              = 0.01f;
constexpr float NOISE_IMU       = 0.004f;
constexpr float NOISE_BARO      = 900.0f;
constexpr float NOISE_BARO_INIT = 9.0f;
constexpr float NOISE_OFFSET    = 0.000001f;

Matrix<3,3> Ad, GdQGdT, P_bar;
Matrix<3,1> Bd, x_bar;
Matrix<1,3> H;
float       R_kf      = NOISE_BARO_INIT;
float       p_initial = 101325.0f;
float       g_net_accel = 0.0f;
float       kf_dt = DT;

constexpr uint8_t MEDIAN_N = 9;
float   med_buf[MEDIAN_N];
uint8_t med_idx  = 0;
bool    med_full = false;

constexpr float AX_OFF =  -0.09909f;
constexpr float AY_OFF =   0.15323f;
constexpr float AZ_OFF =   0.00000f;
constexpr float GX_OFF =   0.00087f;
constexpr float GY_OFF =   0.00666f;
constexpr float GZ_OFF =   0.00529f;

float twoKp = 2.0f * 0.5f;
float twoKi = 2.0f * 0.01f;
float q0 = 1.0f, q1 = 0.0f, q2 = 0.0f, q3 = 0.0f;
float integralFBx = 0.0f, integralFBy = 0.0f, integralFBz = 0.0f;
uint32_t mahonyLastUpdate = 0;

uint32_t last_100hz = 0;

bool     breathing = false;
uint32_t breath_t0 = 0;
Color    breath_col = COL_READY;
constexpr uint32_t BREATH_PERIOD = 2500;

int tempo     = 85;
int wholenote = (60000 * 4) / tempo;
int melody[]  = {
  NOTE_G4,8, NOTE_C4,8, NOTE_DS4,16, NOTE_F4,16,
  NOTE_G4,8, NOTE_C4,8, NOTE_DS4,16, NOTE_F4,16,
  NOTE_G4,8, NOTE_C4,8, NOTE_E4,16,  NOTE_F4,16,
  NOTE_G4,8, NOTE_C4,8, NOTE_E4,16,  NOTE_F4,16,
  NOTE_G4,-4, NOTE_C4,-4,
  NOTE_DS4,16, NOTE_F4,16, NOTE_G4,4, NOTE_C4,4,
  NOTE_DS4,16, NOTE_F4,16,
  NOTE_D4,-1,
  NOTE_F4,-4, NOTE_AS3,-4,
  NOTE_DS4,16, NOTE_D4,16, NOTE_F4,4, NOTE_AS3,-4,
  NOTE_DS4,16, NOTE_D4,16, NOTE_C4,-1
};
int notes = sizeof(melody) / sizeof(melody[0]) / 2;

#ifdef BARO_NO_BLOQUEANTE
enum BaroPhase : uint8_t { BARO_WAIT_P, BARO_WAIT_T };
BaroPhase baroPhase = BARO_WAIT_P;
uint32_t  baroD1 = 0, baroD2 = 0;
uint32_t  last_baro_tick = 0;
constexpr uint32_t BARO_TICK_MS = 5;
bool      baroReady = false;

float   baroPressureGood = 0.0f;
uint8_t baroRejects      = 0;

bool baro_plausible(float p) {
  if (p < 30000.0f || p > 120000.0f) return false;
  if (baroPressureGood == 0.0f) { baroPressureGood = p; return true; }
  if (fabsf(p - baroPressureGood) > 500.0f) {
    if (++baroRejects >= 5) { baroPressureGood = p; baroRejects = 0; return true; }
    return false;
  }
  baroRejects = 0;
  baroPressureGood = p;
  return true;
}

bool baro_service() {
  uint32_t now = millis();
  if (now - last_baro_tick < BARO_TICK_MS) return false;
  last_baro_tick = now;
  uint32_t raw;
  bool nuevo = false;
  if (baroPhase == BARO_WAIT_P) {
    if (baro.readRawResult(raw)) baroD1 = raw;
    baro.startTemperature();
    baroPhase = BARO_WAIT_T;
  } else {
    if (baro.readRawResult(raw)) baroD2 = raw;
    if (baroD1 != 0 && baroD2 != 0) {
      baro.computeMeasurement(baroD1, baroD2);
      if (baro_plausible((float)baro.pressure)) {
        baroReady = true;
        nuevo = true;
      }
    }
    baro.startPressure();
    baroPhase = BARO_WAIT_P;
  }
  return nuevo;
}
#endif

constexpr uint32_t PYRO_PULSE_MS = 500;

PyroCh pyro1{PYRO1_PIN};
PyroCh pyro2{PYRO2_PIN};
bool   pyroArmed = false;

void pyro_arm(bool on) {
  pyroArmed = on;
}

void pyro_fire(PyroCh& p) {
  if (p.fired || !pyroArmed) return;
  digitalWrite(p.pin, HIGH);
  p.t0     = millis();
  p.active = true;
  p.fired  = true;
}

void pyro_fire_all() {
  pyro_fire(pyro1);
  pyro_fire(pyro2);
}

void pyro_service_ch(PyroCh& p) {
  if (p.active && (millis() - p.t0) >= PYRO_PULSE_MS) {
    digitalWrite(p.pin, LOW);
    p.active = false;
  }
}

void pyro_service() {
  pyro_service_ch(pyro1);
  pyro_service_ch(pyro2);
}

void setLED(uint8_t r, uint8_t g, uint8_t b) {
  led.setPixelColor(0, led.Color(r, g, b)); led.show();
}
void setLED(Color c) { setLED(c.r, c.g, c.b); }

void startBreathing(Color c) {
  breathing = true; breath_col = c; breath_t0 = millis();
}
void stopBreathing() { breathing = false; }

void updateBreathing() {
  if (!breathing) return;
  uint32_t t  = (millis() - breath_t0) % BREATH_PERIOD;
  float phase = (float)t / BREATH_PERIOD;
  float bright = (sinf(2.0f * PI * phase - PI / 2.0f) + 1.0f) / 2.0f;
  bright = 0.05f + 0.95f * bright;
  setLED((uint8_t)(breath_col.r * bright),
         (uint8_t)(breath_col.g * bright),
         (uint8_t)(breath_col.b * bright));
}

void playStarWars() {
  for (int i = 0; i < notes * 2; i += 2) {
    int noteDur;
    if (melody[i+1] > 0) noteDur = wholenote / melody[i+1];
    else { noteDur = wholenote / abs(melody[i+1]); noteDur *= 1.5f; }
    setLED(random(255), random(255), random(255));
    tone(BUZZER_PIN, melody[i], noteDur * 0.9);
    delay(noteDur);
    noTone(BUZZER_PIN);
  }
}

void beep(uint16_t freq = 1000, uint16_t ms = 200) {
  tone(BUZZER_PIN, freq, ms); delay(ms + 20); noTone(BUZZER_PIN);
}

float filtroMediana(float v) {
  med_buf[med_idx] = v;
  med_idx = (med_idx + 1) % MEDIAN_N;
  if (med_idx == 0) med_full = true;
  uint8_t n = med_full ? MEDIAN_N : med_idx;
  float sorted[MEDIAN_N];
  memcpy(sorted, med_buf, n * sizeof(float));
  for (uint8_t i = 0; i < n-1; i++)
    for (uint8_t j = 0; j < n-1-i; j++)
      if (sorted[j] > sorted[j+1]) { float t=sorted[j]; sorted[j]=sorted[j+1]; sorted[j+1]=t; }
  return sorted[n / 2];
}

float calculate_height(float Pa) {
  return (-(powf(Pa / p_initial, 1.0f / 5.257f) - 1.0f) * (15.0f + 273.15f) / 0.0065f);
}

#ifdef BARO_NO_BLOQUEANTE
void calibrate_baro(uint16_t n = 200) {
  double acc = 0.0;
  uint16_t got = 0;
  uint32_t guard = millis();
  while (got < n) {
    if (baro_service()) {
      acc += baroPressureGood;
      filtroMediana(baroPressureGood);
      got++;
    }
    if (millis() - guard > 10000) break;
    delay(1);
  }
  if (got > 0) p_initial = (float)(acc / got);
  x_bar.Fill(0.0f); P_bar.Fill(0.0f);
  P_bar(0,0) = P_bar(1,1) = P_bar(2,2) = 0.1f;
  R_kf = NOISE_BARO_INIT;
}
#else
void calibrate_baro(uint16_t n = 200) {
  double acc = 0.0;
  for (uint16_t i = 0; i < n; i++) {
    baro.update(); acc += baro.pressure;
    filtroMediana(baro.pressure); delay(10);
  }
  p_initial = (float)(acc / n);
  x_bar.Fill(0.0f); P_bar.Fill(0.0f);
  P_bar(0,0) = P_bar(1,1) = P_bar(2,2) = 0.1f;
  R_kf = NOISE_BARO_INIT;
}
#endif

void kalman_set_dt(float dt) {
  kf_dt = dt;
  Ad = { 1.0f, dt, dt*dt/2.0f,
         0.0f, 1.0f, dt,
         0.0f, 0.0f, 1.0f };
  Bd = { dt*dt/2.0f, dt, 0.0f };
  Matrix<3,2> Gd = { dt,   dt*dt/2.0f,
                     1.0f, dt,
                     0.0f, 1.0f };
  Matrix<2,2> Q; Q.Fill(0.0f);
  Q(0,0) = NOISE_IMU; Q(1,1) = NOISE_OFFSET;
  GdQGdT = Gd * Q * ~Gd;
}

void kalman_init() {
  kalman_set_dt(DT);
  H = { 1.0f, 0.0f, 0.0f };
  x_bar.Fill(0.0f); P_bar.Fill(0.0f);
  P_bar(0,0) = P_bar(1,1) = P_bar(2,2) = 0.1f;
  R_kf = NOISE_BARO_INIT;
}

float R_interpolation(float vel) {
  constexpr float lo=20.0f, hi=100.0f, f_lo=0.3981f, f_hi=1.0f;
  const float m = (f_lo - f_hi) / (lo - hi);
  const float b = f_hi - m * hi;
  if (vel < lo) return powf(f_lo, 5.0f);
  if (vel < hi) return powf(m * vel + b, 5.0f);
  return f_hi;
}

void kalman_step(float net_accel, float alt_agl) {
  switch (fsm.state) {
    case CALIBRATING:
    case READY:     R_kf = NOISE_BARO_INIT; break;
    case THRUSTING: R_kf = NOISE_BARO;      break;
    case COASTING:  R_kf = NOISE_BARO * R_interpolation(fabsf(x_bar(1,0))); break;
    default: break;
  }
  float u = net_accel - x_bar(2,0);
  Matrix<3,1> x_hat = Ad * x_bar + Bd * u;
  Matrix<3,3> P_hat = Ad * P_bar * ~Ad + GdQGdT;
  float S       = (H * P_hat * ~H)(0,0) + R_kf;
  Matrix<3,1> K = P_hat * ~H * (1.0f / S);
  float innov   = alt_agl - (H * x_hat)(0,0);
  x_bar         = x_hat + K * innov;
  P_bar         = (Identity<3>() - K * H) * P_hat;
  if (fsm.state >= THRUSTING) x_bar(2,0) = x_hat(2,0);
  if (fsm.state >= DROGUE)    x_bar(2,0) = 0.0f;
}

void MahonyUpdate(float gx, float gy, float gz,
                  float ax, float ay, float az) {
  uint32_t now = micros();
  float sampleFreq = (mahonyLastUpdate != 0)
                     ? 1000000.0f / (now - mahonyLastUpdate)
                     : 100.0f;
  mahonyLastUpdate = now;

  float norm, halfvx, halfvy, halfvz, halfex, halfey, halfez, qa, qb, qc;

  if (!((ax == 0.0f) && (ay == 0.0f) && (az == 0.0f))) {
    norm = sqrtf(ax*ax + ay*ay + az*az);
    ax /= norm; ay /= norm; az /= norm;

    halfvx = q1*q3 - q0*q2;
    halfvy = q0*q1 + q2*q3;
    halfvz = q0*q0 - 0.5f + q3*q3;

    halfex = ay*halfvz - az*halfvy;
    halfey = az*halfvx - ax*halfvz;
    halfez = ax*halfvy - ay*halfvx;

    if (twoKi > 0.0f) {
      integralFBx += twoKi * halfex / sampleFreq;
      integralFBy += twoKi * halfey / sampleFreq;
      integralFBz += twoKi * halfez / sampleFreq;
      gx += integralFBx; gy += integralFBy; gz += integralFBz;
    } else {
      integralFBx = integralFBy = integralFBz = 0.0f;
    }

    gx += twoKp * halfex;
    gy += twoKp * halfey;
    gz += twoKp * halfez;
  }

  gx *= 0.5f / sampleFreq;
  gy *= 0.5f / sampleFreq;
  gz *= 0.5f / sampleFreq;

  qa = q0; qb = q1; qc = q2;
  q0 += (-qb*gx - qc*gy - q3*gz);
  q1 += ( qa*gx + qc*gz - q3*gy);
  q2 += ( qa*gy - qb*gz + q3*gx);
  q3 += ( qa*gz + qb*gy - qc*gx);

  norm = sqrtf(q0*q0 + q1*q1 + q2*q2 + q3*q3);
  q0 /= norm; q1 /= norm; q2 /= norm; q3 /= norm;
}

static uint8_t crc8(const uint8_t* data, uint8_t len) {
  uint8_t crc = 0x00;
  while (len--) {
    crc ^= *data++;
    for (uint8_t i = 0; i < 8; i++)
      crc = (crc & 0x80) ? (crc << 1) ^ 0x07 : (crc << 1);
  }
  return crc;
}

void send_packet(const F405Payload& p) {
  constexpr uint8_t LEN = sizeof(F405Payload);
  uint8_t buf[LEN + 4];
  buf[0] = 0xAA;
  buf[1] = 0x55;
  buf[2] = LEN;
  memcpy(&buf[3], &p, LEN);
  buf[3 + LEN] = crc8(&buf[3], LEN);
  SerialG071.write(buf, sizeof(buf));
}

void fsm_change_state(FlightState nuevo) {
  fsm.prev = fsm.state; fsm.state = nuevo;
  fsm.mem[0] = fsm.mem[1] = fsm.mem[2] = 0;
  if (nuevo == THRUSTING) fsm.thrust_t = millis();
}

void fsm_calibrating(float ax, float ay, float az,
                     float gx, float gy, float gz) {
  if (fabsf(fsm.old_ax-ax) < ALLOWED_ACC_ERR  &&
      fabsf(fsm.old_ay-ay) < ALLOWED_ACC_ERR  &&
      fabsf(fsm.old_az-az) < ALLOWED_ACC_ERR  &&
      fabsf(fsm.old_gx-gx) < ALLOWED_GYRO_ERR &&
      fabsf(fsm.old_gy-gy) < ALLOWED_GYRO_ERR &&
      fabsf(fsm.old_gz-gz) < ALLOWED_GYRO_ERR) {
    fsm.mem[0]++;
  } else {
    if (fsm.mem[0] > MOTION_ALERT_MIN) tone(BUZZER_PIN, 1500, 120);
    fsm.mem[0] = 0;
  }
  fsm.old_ax=ax; fsm.old_ay=ay; fsm.old_az=az;
  fsm.old_gx=gx; fsm.old_gy=gy; fsm.old_gz=gz;

  if (fsm.mem[0] > THRESH_CALIB) {
    fsm_change_state(READY);
  }
}

void fsm_ready(float ax, float ay, float az) {
  float mag2 = ax*ax + ay*ay + az*az;
  if (mag2 > LIFTOFF_THRESH * LIFTOFF_THRESH) fsm.mem[1]++;
  else fsm.mem[1] = 0;
  if (fsm.mem[1] > THRESH_LIFTOFF) fsm_change_state(THRUSTING);
}

void fsm_thrusting() {
  float accel_kf = g_net_accel + x_bar(2,0);
  if (accel_kf < 0) fsm.mem[0]++;
  else              fsm.mem[0] = 0;
  if (fsm.mem[0] > THRESH_COASTING) fsm_change_state(COASTING);
}

void fsm_coasting() {
  if (x_bar(1,0) < 0) fsm.mem[0]++;
  if (fsm.mem[0] > THRESH_APOGEE) {
    if ((millis() - fsm.thrust_t) < MIN_THRUST_APOGEE)
      fsm_change_state(TOUCHDOWN);
    else
      fsm_change_state(DROGUE);
  }
}

void fsm_descent() {
  if (fabsf(x_bar(1,0)) < VEL_TOUCHDOWN) fsm.mem[0]++;
  else                                    fsm.mem[0] = 0;
  if (fsm.mem[0] > THRESH_TOUCHDOWN) fsm_change_state(TOUCHDOWN);
}

void update_fsm(float ax, float ay, float az,
                float gx, float gy, float gz) {
  switch (fsm.state) {
    case CALIBRATING: fsm_calibrating(ax,ay,az,gx,gy,gz); break;
    case READY:       fsm_ready(ax,ay,az);                 break;
    case THRUSTING:   fsm_thrusting();                     break;
    case COASTING:    fsm_coasting();                      break;
    case DROGUE:      fsm_descent();                       break;
    case MAIN_CHUTE:  break;
    case TOUCHDOWN:   break;
    default:          break;
  }
}

void on_state_change() {
  stopBreathing();
  Serial.print(">>> "); Serial.println(STATE_NAMES[fsm.state]);
  switch (fsm.state) {
    case CALIBRATING:
      startBreathing(COL_CALIBRATING);
      pyro_arm(false);
      break;
    case READY:
      startBreathing(COL_READY);
      pyro_arm(true);
      break;
    case THRUSTING:   setLED(COL_THRUSTING); break;
    case COASTING:    setLED(COL_COASTING);  break;
    case DROGUE:
      setLED(COL_DROGUE);
      pyro_fire_all();
      tone(BUZZER_PIN, 1200, 400);
      break;
    case MAIN_CHUTE:  break;
    case TOUCHDOWN:
      setLED(COL_TOUCHDOWN);
      pyro_arm(false);
      tone(BUZZER_PIN, 800, 400);
      break;
  }
}

void setup() {
  pinMode(PYRO1_PIN, OUTPUT); digitalWrite(PYRO1_PIN, LOW);
  pinMode(PYRO2_PIN, OUTPUT); digitalWrite(PYRO2_PIN, LOW);

  Serial.begin(115200);
  SerialG071.begin(460800);

  analogReadResolution(12);

  led.begin(); led.setBrightness(120); setLED(COL_CALIBRATING);

  pinMode(BARO_CS, OUTPUT); digitalWrite(BARO_CS, HIGH);
  SPI.begin();

  if (!imu.begin_SPI(IMU_CS)) {
    Serial.println("ERROR: IMU");
    while (1) { setLED(255,0,0); delay(200); setLED(0,0,0); delay(200); }
  }
  imu.setAccelRange(LSM6DSO32_ACCEL_RANGE_32_G);
  imu.setGyroRange(LSM6DS_GYRO_RANGE_2000_DPS);
  imu.setAccelDataRate(LSM6DS_RATE_104_HZ);
  imu.setGyroDataRate(LSM6DS_RATE_104_HZ);

#ifdef BARO_NO_BLOQUEANTE
  baro.begin(); baro.setOSR(MS5611_OSR_1024); delay(100);
  baro.startPressure();
  baroPhase      = BARO_WAIT_P;
  baroD1 = baroD2 = 0;
  baroReady      = false;
  last_baro_tick = millis();
#else
  baro.begin(); baro.setOSR(MS5611_OSR_4096); delay(100);
#endif

  calibrate_baro(200);
  kalman_init();

#ifdef BENCH_TEST
  Serial.println("BENCH_TEST");
#else
  Serial.println("VUELO REAL");
#endif
#ifdef BARO_NO_BLOQUEANTE
  Serial.println("BARO: no bloqueante OSR1024");
#else
  Serial.println("BARO: bloqueante OSR4096");
#endif

  playStarWars();
  setLED(0,0,0); delay(300);
  startBreathing(COL_CALIBRATING);

  IWatchdog.begin(4000000);

  last_100hz = millis();
  Serial.println("Listo.");
}

void loop() {
  IWatchdog.reload();
  uint32_t now = millis();
  updateBreathing();
  pyro_service();
#ifdef BARO_NO_BLOQUEANTE
  baro_service();
#endif

  if (now - last_100hz >= 10) {
    float dt = (now - last_100hz) / 1000.0f;
    last_100hz = now;
    if (dt < 0.005f) dt = 0.005f;
    if (dt > 0.050f) dt = 0.050f;
    if (fabsf(dt - kf_dt) > 0.002f) kalman_set_dt(dt);

#ifndef BARO_NO_BLOQUEANTE
    baro.update();
#endif

    sensors_event_t ev_a, ev_g, ev_t;
    imu.getEvent(&ev_a, &ev_g, &ev_t);

    float ax = ev_a.acceleration.x - AX_OFF;
    float ay = ev_a.acceleration.y - AY_OFF;
    float az = ev_a.acceleration.z - AZ_OFF;
    float gx = ev_g.gyro.x - GX_OFF;
    float gy = ev_g.gyro.y - GY_OFF;
    float gz = ev_g.gyro.z - GZ_OFF;

    MahonyUpdate(gx, gy, gz, ax, ay, az);

#ifdef BARO_NO_BLOQUEANTE
    if (baroReady) {
      float press_filt = filtroMediana(baroPressureGood);
      float alt_filt   = calculate_height(press_filt);
      g_net_accel = -(ay + 9.81f);
      kalman_step(g_net_accel, alt_filt);
    }
#else
    float press_filt = filtroMediana((float)baro.pressure);
    float alt_filt   = calculate_height(press_filt);
    g_net_accel = -(ay + 9.81f);
    kalman_step(g_net_accel, alt_filt);
#endif

    if (isnan(x_bar(0,0)) || isinf(x_bar(0,0)) ||
        isnan(x_bar(1,0)) || isinf(x_bar(1,0))) {
      x_bar.Fill(0.0f); P_bar.Fill(0.0f);
      P_bar(0,0) = P_bar(1,1) = P_bar(2,2) = 0.1f;
    }

    FlightState estado_antes = fsm.state;
    update_fsm(ax, ay, az, gx, gy, gz);
    if (fsm.state != estado_antes) on_state_change();

    F405Payload pkt;
    pkt.t_ms    = now;
    pkt.state   = (uint8_t)fsm.state;
    pkt.q0_s    = (int16_t)(q0 * 32000.0f);
    pkt.q1_s    = (int16_t)(q1 * 32000.0f);
    pkt.q2_s    = (int16_t)(q2 * 32000.0f);
    pkt.q3_s    = (int16_t)(q3 * 32000.0f);
    pkt.ax_g100 = (int16_t)((ax / 9.81f) * 100.0f);
    pkt.gx100   = (int16_t)(gx * 100.0f);
    pkt.alt_m   = x_bar(0,0);
    pkt.vel_ms  = x_bar(1,0);
    send_packet(pkt);
  }
}