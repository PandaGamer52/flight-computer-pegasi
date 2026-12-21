#include "nav.h"
#include "config.h"
#include "sensors.h"
#include "fsm.h"

Matrix<3,3> Ad, GdQGdT, P_bar;
Matrix<3,1> Bd, x_bar;
Matrix<1,3> H;
float       R_kf      = 9.0f;
float       p_initial = 101325.0f;
float       g_net_accel = 0.0f;
float       kf_dt = DT;

constexpr uint8_t MEDIAN_N = 9;
float   med_buf[MEDIAN_N];
uint8_t med_idx  = 0;
bool    med_full = false;

float q0 = 1.0f, q1 = 0.0f, q2 = 0.0f, q3 = 0.0f;
float integralFBx = 0.0f, integralFBy = 0.0f, integralFBz = 0.0f;
uint32_t mahonyLastUpdate = 0;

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
void calibrate_baro(uint16_t n) {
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
void calibrate_baro(uint16_t n) {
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
