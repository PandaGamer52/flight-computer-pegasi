#pragma once
#include <Arduino.h>

// ══════════════════════════════════════════════════════════════════
//  MODO CONFIGURACIÓN POR USB (nuevo en Golo 2)
//  Si al encender hay USB (USB_DETE), no entra a vuelo: queda
//  desarmada, LED azul, y la interfaz manda comandos JSON por línea:
//  {"c":"hello"} {"c":"cfg_get"} {"c":"cfg_set","k":"PYRO_PULSE_MS","v":500}
//  {"c":"cfg_save"} {"c":"test","s":"imu|baro|mag|ina|flash|sd|radio|gps"}
//  {"c":"stream","hz":20} {"c":"cal","s":"imu"} {"c":"cont"}
//  {"c":"confirm"} -> código, {"c":"pyro_fire","ch":1,"code":"1234"}
//  {"c":"rec_list"} {"c":"rec_erase","code":"1234"} {"c":"reboot"}
// ══════════════════════════════════════════════════════════════════
bool usb_present();              // USB_DETE con 50 ms de debounce
void usbcmd_begin();
void usbcmd_update(uint32_t now);
