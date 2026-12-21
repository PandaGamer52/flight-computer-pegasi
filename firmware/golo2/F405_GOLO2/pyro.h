#pragma once
#include <Arduino.h>

// ══════════════════════════════════════════════════════════════════
//  PYRO — igual que LAZARUS (no bloqueante, un disparo por canal),
//  con el paso nuevo de Golo 2: PYRO_EN en alto PYRO_EN_LEAD_MS antes
//  de prender el cerillo PYRO_PULSE_MS.
// ══════════════════════════════════════════════════════════════════
struct PyroCh {
  uint8_t  pin;
  uint32_t t0     = 0;
  bool     active = false;
  bool     fired  = false;
  uint8_t  phase  = 0;      // nuevo: 0 libre, 1 PYRO_EN encendiéndose, 2 cerillo en alto
};

extern PyroCh pyroDrogue, pyroMain;
extern bool   pyroArmed;

void pyro_safe_init();      // primera línea de setup(): todo en LOW
void pyro_arm(bool on);
void pyro_fire(PyroCh& p);
void pyro_service();
bool pyro_test_fire(PyroCh& p);   // solo modo USB: ignora armado y "fired"

// ══════════════════════════════════════════════════════════════════
//  CONTINUIDAD — V_PYRO1/2 (divisor 75k/8.2k). En Golo 2 solo hay
//  voltaje con PYRO_EN en alto, así que cada 250 ms se prende
//  PYRO_EN CONT_SETTLE_MS, se lee y se apaga. Mientras, los LEDs
//  CH1/CH2 de la placa parpadean si hay cerillo.
// ══════════════════════════════════════════════════════════════════
extern bool  contDrogueOk, contMainOk;
extern float contDrogueV, contMainV;     // V en el ADC

void  task_continuity();
bool  pyro_continuity_ok();
bool  pyro_cont_fresh();                 // true una vez después de cada lectura
float pyro_cont_expected(float vbat);    // V esperado en el ADC con cerillo
uint8_t pyro_bits_cont();                // telemetría
uint8_t pyro_bits_state();
