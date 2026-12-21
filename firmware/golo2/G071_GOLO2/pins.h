#pragma once
#include <Arduino.h>

// Golo 2 · STM32G071GBU6 · esquemático SCH_Schematic1_2026-11-20

// SPI1 (E22 y microSD)
#define PIN_SPI_SCK2   PA1
#define PIN_SPI_MISO2  PA6
#define PIN_SPI_MOSI2  PA7

// E22-900M22S (SX1262)
#define PIN_E22_CS     PB0
#define PIN_E22_DIO1   PA0
#define PIN_E22_RST    PA15
#define PIN_E22_BUSY   PB4
#define PIN_E22_TXEN   PA4
#define PIN_E22_RXEN   PA5   // DIO2 del módulo no está conectado

// microSD
#define PIN_SD_CS      PB1

// MAX-M10S por USART2
#define PIN_GPS_TX     PA2
#define PIN_GPS_RX     PA3
#define PIN_GPS_RST    PB8

// USART1 al F405 (igual que G071_LAZARUS: RX PB7, TX PB6)
#define PIN_F405_RX    PB_7
#define PIN_F405_TX    PB_6

// USART2 del GPS como en G071_LAZARUS (PA3/PA2, función ALT1)
#define PIN_GPS_RX_UART PA3_ALT1
#define PIN_GPS_TX_UART PA2_ALT1

#define PIN_TELEM_LED  PB5
