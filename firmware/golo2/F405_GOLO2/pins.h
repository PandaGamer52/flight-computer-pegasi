#pragma once
#include <Arduino.h>

// ══════════════════════════════════════════════════════════════════
//  PINES · Golo 2 (STM32F405RGT6, esquemático 2026-11-20)
//  Mismos nombres que en LAZARUS; a la derecha, qué cambió.
// ══════════════════════════════════════════════════════════════════

#define BARO_CS         PA4     // igual
#define IMU_CS          PC5     // igual
#define LED_PIN         PB12    // antes PB10 (PB10 ahora es SCL del I2C2)
#define BUZZER_PIN      PC11    // igual
#define PYRO_DROGUE_PIN PB8     // MCU_PYRO1, antes PC9
#define PYRO_MAIN_PIN   PB9     // MCU_PYRO2, antes PC10
#define PYRO_EN_PIN     PB7     // nuevo: PYRO_EN -> TC7S08 -> Q5 alimenta PYROH

#define PYRO_CONT_DROGUE_PIN PC0   // V_PYRO1, igual
#define PYRO_CONT_MAIN_PIN   PC1   // V_PYRO2, igual
// Los LEDs de continuidad PB0/PB1 ya no existen en la placa: ahora son
// CH1/CH2 por hardware y prenden cuando PYRO_EN está en alto.

#define FLASH_CS        PC12    // igual
#define FLASH_MOSI      PC3     // SPI2, igual
#define FLASH_MISO      PC2
#define FLASH_SCK       PB13

#define G071_RX         PA10    // igual (SerialG071)
#define G071_TX         PA9

// Nuevo en Golo 2
#define USB_DET_PIN     PA15    // USB_DETE, divisor de VBUS
#define I2C_SCL_PIN     PB10    // I2C2: INA226 (0x40) e IIS2MDC (0x1E)
#define I2C_SDA_PIN     PB11
#define BUTTON_PIN      PC10
#define PWM1_PIN        PB6
#define PWM2_PIN        PB3
#define PWM3_PIN        PB4
#define PWM4_PIN        PB5
