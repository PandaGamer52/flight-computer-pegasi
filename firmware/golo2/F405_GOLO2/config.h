#pragma once
#include <Arduino.h>

// ══════════════════════════════════════════════════════════════════
//  INTERRUPTORES (los mismos de LAZARUS)
// ══════════════════════════════════════════════════════════════════
#define BENCH_TEST              // comentar para VUELO REAL
//#define BARO_NO_BLOQUEANTE    // descomentar para baro OSR1024 no bloqueante

constexpr float DT = 0.01f;

// ══════════════════════════════════════════════════════════════════
//  PARÁMETROS · mismos nombres y valores que LAZARUS.
//  Ya no son constexpr para poder cambiarlos por USB y guardarlos en
//  la W25Q128. Si la flash no tiene configuración válida, se quedan
//  los valores de config.cpp.
// ══════════════════════════════════════════════════════════════════
extern float    LIFTOFF_THRESH, MAIN_ALTITUDE_M, VEL_TOUCHDOWN;
extern uint32_t MIN_THRUST_APOGEE;

extern float    ALLOWED_ACC_ERR, ALLOWED_GYRO_ERR;
extern uint16_t THRESH_CALIB, THRESH_LIFTOFF, THRESH_COASTING, THRESH_APOGEE,
                THRESH_MAIN, THRESH_TOUCHDOWN, MOTION_ALERT_MIN;

extern float    NOISE_IMU, NOISE_BARO, NOISE_BARO_INIT, NOISE_OFFSET;
extern float    AX_OFF, AY_OFF, AZ_OFF, GX_OFF, GY_OFF, GZ_OFF;
extern float    twoKp, twoKi;

// Pirotecnia (nuevo: PYRO_EN antes del cerillo)
extern uint32_t PYRO_EN_LEAD_MS;        // 500 ms
extern uint32_t PYRO_PULSE_MS;          // 500 ms
extern bool     PYRO_CONT_ENABLE;       // sin continuidad no pasa a READY
extern float    CONT_THRESHOLD_V;       // 0.3 V en el ADC
constexpr float CONT_DIVIDER   = 8.2f / (75.0f + 8.2f);   // R16 8.2k a GND, R23 75k arriba
constexpr uint32_t CONT_SETTLE_MS = 30;  // PYRO_EN en alto antes de leer (C8 1 uF)

// Batería (INA226)
extern uint8_t  BAT_CELLS;
extern float    SHUNT_OHM;              // R39
extern float    BAT_ALERT_CELL;

// Radio (se le manda al G071; debe coincidir con la estación)
extern float    LORA_MHZ, LORA_BW;
extern uint8_t  LORA_SF, LORA_CR;
extern int8_t   LORA_POWER;
extern uint16_t LORA_TX_MS;

extern char     MISSION[16];

// ══════════════════════════════════════════════════════════════════
//  Guardado en flash y acceso por nombre (modo USB)
// ══════════════════════════════════════════════════════════════════
enum CfgType : uint8_t { T_F32, T_U32, T_U16, T_U8, T_I8, T_BOOL };
struct CfgField { const char *name; void *ptr; CfgType type; float lo, hi; bool modeDep; };
extern const CfgField CFG_FIELDS[];
extern const uint8_t  CFG_FIELD_COUNT;

void  config_defaults();          // regresa todo a los valores de este firmware
bool  config_load();              // true si había configuración válida en la flash
bool  config_save();
bool  config_from_flash();
uint32_t config_seq();
bool  config_set(const char *name, float v);
float config_get(const CfgField &f);
