# Firmware Golo 2 · GOLO Labs

Tres sketches de Arduino. Cada carpeta se abre con su `.ino` (el main, sin defines);
las demás pestañas son los módulos. `golo_protocol.h` debe ser idéntico en las tres.

| Carpeta | Placa en Arduino IDE (core STM32 2.9) | Notas |
|---|---|---|
| [F405_GOLO2](F405_GOLO2) | Generic STM32F4 series · Generic F405RGTx · USB support: CDC (generic Serial supersede U(S)ART) | Tu LAZARUS más reciente (continuidad, registros en flash con Adafruit_SPIFlash, drogue en DROGUE y main en MAIN). BENCH_TEST y BARO_NO_BLOQUEANTE están en config.h. Reloj HSE 8 MHz en clock.cpp |
| G071_GOLO2 | Generic STM32G0 series · Generic G071GBUx · USB: None | E22-900M22S (SX1262), GPS MAX-M10S, microSD |
| GS_GOLO2 | La misma placa que usabas con GS_LAZARUS | RFM95W (SX1276), CSV a 115200 |

Las librerías vienen en [`/libraries`](../../libraries).

Librerías: RadioLib 7.7.1, SparkFun u-blox GNSS 2.2.28, SdFat 2.3.0, ArduinoJson 7.x,
Adafruit LSM6DS, MS5611 (0.1.0), Adafruit NeoPixel, BasicLinearAlgebra, Adafruit SPIFlash.

Radio: 916 MHz, BW 250, SF7, CR 4/5, sync 0x12, preámbulo 8 en los dos lados.

CSV de la estación: las 21 columnas de GS_LAZARUS y al final
`vbat,ibat,bat_pct,cont1,cont2,pyro,flags` (cont: 1 ok, 0 abierto, 2 sin leer).

Continuidad: divisor 75k/8.2k (CONT_DIVIDER en config.h). Con cerillo y 3S llena, el ADC ve ~1.2 V;
abierto ~0 V; umbral CONT_THRESHOLD_V = 0.3 V como en LAZARUS. PYRO_EN se prende 30 ms cada 250 ms
para leer, y en ese rato parpadean los LEDs CH1/CH2 de la placa si hay cerillo.

W25Q128: registros de máximos en 0x0000-0x3FFF (igual que LAZARUS), configuración A/B en 0x10000 y 0x11000.

Por confirmar antes de volar: shunt R39 (SHUNT_OHM, default 10 mΩ).
TVS D6 SMAJ15CA: no alimentar con 4S o más.

## Antes de volar

- En `F405_GOLO2/config.h` está activo `#define BENCH_TEST`, con umbrales de banco (despegue a 12 m/s², paracaídas
  principal a 3 m). **Coméntalo para un vuelo real** (35 m/s² y 450 m) y vuelve a compilar.
- `SHUNT_OHM` (config.cpp) vale 10 mΩ por defecto; el manual v2.0 indica un shunt de 2 mΩ. Pon el valor
  real de R39 o la corriente medida saldrá mal.
