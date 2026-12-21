<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/golo-labs-logo-blanco.svg">
    <img src="docs/images/golo-labs-logo-negro.svg" alt="GOLO Labs" width="220">
  </picture>
</p>

<h1 align="center">Computadora de vuelo GOLO</h1>
<p align="center">Aviónica con dos STM32 para cohetes de alta potencia: doble despliegue, telemetría LoRa y estación terrena en el navegador.<br>
<b>1.er lugar ENMICE 2025 · 5.º lugar LASC 2025</b></p>
<p align="center"><a href="README.md">English</a> · <b>Español</b> · <a href="docs/GOLO_User_Manual_v2.0.pdf">Manual de usuario (PDF, en inglés)</a></p>

| Frente | Reverso | Con su case |
|---|---|---|
| ![Frente de la GOLO 2](docs/images/golo2/frente.jpg) | ![Reverso de la GOLO 2](docs/images/golo2/reverso.jpg) | ![GOLO 2 junto a su case](docs/images/golo2/placa_y_case.jpg) |

> [!WARNING]
> El firmware de GOLO 2 viene en **modo de banco**: despegue a 12 m/s² y paracaídas principal a 3 m. Antes de un vuelo real, comenta
> `#define BENCH_TEST` en [`config.h`](firmware/golo2/F405_GOLO2/config.h) y vuelve a compilar. GOLO 2 sigue en pruebas de banco;
> los vuelos hechos hasta ahora fueron con la placa anterior. Vuela siempre con un sistema de recuperación independiente de respaldo.

## Hardware

| | GOLO 2 (actual) |
|---|---|
| MCU de vuelo | STM32F405RGT6: sensores, filtro de Kalman, máquina de estados, pirotecnia |
| MCU de telemetría | STM32G071GBU6: radio, GPS, microSD |
| Sensores | IMU LSM6DSO32 (±32 g), barómetro MS5611, magnetómetro IIS2MDC, GNSS MAX-M10S, monitor de energía INA226 |
| Radio | Ebyte E22-900M22S (SX1262), 916 MHz, hasta 22 dBm |
| Memoria | Flash W25Q128 (16 MB) y microSD |
| Salidas | 2 canales pirotécnicos con etapa de armado y continuidad, 4 PWM |
| Alimentación | 7.4 a 15 V (LiPo 2S o 3S) |

![Arquitectura de la GOLO 2](docs/images/golo2/arquitectura.png)

Esquemáticos: [GOLO 2](hardware/golo2/SCH_GOLO2_2026-11-20.pdf) · [P.E.G.A.S.I., placa anterior](hardware/pegasi/SCH_Schematic1_pegasi.pdf)

## Estación terrena

Es una app local, sin instalar nada. Descarga este repositorio, abre [`ground-station/index.html`](ground-station) en Chrome o Edge de escritorio
y pulsa **Ver demostración sin hardware** para probarla sin placa. Muestra la telemetría en vivo y, por USB, configura la GOLO y prueba sus sensores.

| Vuelo en vivo | Configuración |
|---|---|
| ![Vuelo en vivo, datos de demostración](docs/images/app/vuelo_en_vivo.jpg) | ![Configurar Golo, datos de demostración](docs/images/app/configurar.jpg) |
| ![Testeo de sensores, datos de demostración](docs/images/app/testeo.jpg) | ![Mapa, datos de demostración](docs/images/app/mapa.jpg) |

## Compilar el firmware

1. Instala Arduino IDE y el **core STM32 2.9.0**.
2. Copia las carpetas que están dentro de [`libraries/`](libraries) a tu carpeta `Arduino/libraries`.
3. Abre un sketch de [`firmware/golo2/`](firmware/golo2), elige su placa y súbelo.

La configuración de placa de cada sketch está en [`firmware/README.md`](firmware/README.md).

## Carpetas

| Carpeta | Contenido |
|---|---|
| [`firmware/golo2`](firmware/golo2) | Computadora de vuelo, MCU de telemetría y receptor de GOLO 2 |
| [`firmware/ignitor`](firmware/ignitor) | Ignitor remoto por LoRa |
| [`firmware/legacy`](firmware/legacy) | LAZARUS y los primeros sketches P.E.G.A.S.I. |
| [`ground-station`](ground-station) | Estación terrena actual |
| [`ground-station-legacy`](ground-station-legacy) | Estación anterior en Python, Cesium y MATLAB |
| [`libraries`](libraries) | Librerías de Arduino, con versión y licencia |
| [`hardware`](hardware) | Esquemáticos |
| [`docs`](docs) | Manual de usuario e imágenes |

## Diferencias entre el manual y el firmware

El manual v2.0 describe funciones que este firmware todavía no tiene:

- **Acciones:** el firmware dispara el pyro 1 en el apogeo y el pyro 2 a la altura del principal. Las 8 acciones configurables por evento no están implementadas.
- **Datos de vuelo:** la GOLO no aparece como memoria USB. Lee los registros de la flash desde la app o saca el CSV de la microSD.
- **Link phrase:** no está implementada. La configuración de radio de la GOLO y del receptor debe coincidir.
- **Nombre del sketch:** `Main_F405` en el manual es `F405_GOLO2` aquí.

## Licencia y créditos

[GPL-3.0](LICENSE). La máquina de estados y la estimación de altitud están basadas en [CATS](https://github.com/catsystems/cats-embedded) (GPL-3.0). Los créditos de terceros están en [NOTICE.md](NOTICE.md).

Hecho por GOLO Labs y Laika Aerospace (IPN, ESIME Ticomán), México.
