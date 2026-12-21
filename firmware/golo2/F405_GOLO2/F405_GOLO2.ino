// ─────────────────────────────────────────────────────────────
//  GOLO Labs · Golo 2 · STM32F405 (computadora de vuelo)
//  Lógica de vuelo de LAZARUS. Las pestañas de esta carpeta:
//    config.h     BENCH_TEST, BARO_NO_BLOQUEANTE y todos los parámetros
//    pins.h       pines de Golo 2 (con los nombres de LAZARUS)
//    sensors.*    IMU, barómetro (bloqueante o no) y magnetómetro
//    nav.*        mediana, Kalman y Mahony
//    fsm.*        máquina de estados y acciones por estado
//    pyro.*       PYRO_EN 500 ms -> cerillo 500 ms, continuidad
//    flashrec.*   registros de máximos en la W25Q128
//    battery.*    INA226
//    link.*       UART al G071
//    flight.*     setup de vuelo y lazo de 100 Hz
//    usbcmd.*     modo Configuración por USB
//
//  Arduino IDE: "Generic STM32F4 series", "Generic F405RGTx",
//  USB support: "CDC (generic 'Serial' supersede U(S)ART)".
// ─────────────────────────────────────────────────────────────
#include <IWatchdog.h>
#include "config.h"
#include "ui.h"
#include "sensors.h"
#include "pyro.h"
#include "battery.h"
#include "link.h"
#include "flashrec.h"
#include "flight.h"
#include "usbcmd.h"

bool usbMode = false;

void setup() {
  pyro_safe_init();          // lo primero: cerillos y PYRO_EN en LOW

  Serial.begin(115200);
  link_begin();
  ui_begin();
  config_load();             // parámetros guardados por USB; si no hay, los de config.cpp
  sensors_begin();
  battery_begin();           // usa SHUNT_OHM, por eso va después de config_load()

  usbMode = usb_present();
  if (usbMode) usbcmd_begin();
  else         flight_begin();

  IWatchdog.begin(4000000);
}

void loop() {
  IWatchdog.reload();
  uint32_t now = millis();
  updateBreathing();
  pyro_service();
  task_continuity();
  battery_update(now);
  link_update(now);

  if (usbMode) usbcmd_update(now);
  else         flight_update(now);
}
