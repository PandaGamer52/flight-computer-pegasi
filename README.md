<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/golo-labs-logo-blanco.svg">
    <img src="docs/images/golo-labs-logo-negro.svg" alt="GOLO Labs" width="220">
  </picture>
</p>

<h1 align="center">GOLO Flight Computer</h1>
<p align="center">Dual-STM32 avionics for high-power rockets: dual deployment, LoRa telemetry and a browser ground station.<br>
<b>ENMICE 2025 winner · 5th place, LASC 2025</b></p>
<p align="center"><b>English</b> · <a href="README.es.md">Español</a> · <a href="docs/GOLO_User_Manual_v2.0.pdf">User manual (PDF)</a></p>

| Front | Back | With case |
|---|---|---|
| ![Front of the GOLO 2 board](docs/images/golo2/frente.jpg) | ![Back of the GOLO 2 board](docs/images/golo2/reverso.jpg) | ![GOLO 2 next to its case](docs/images/golo2/placa_y_case.jpg) |

> [!WARNING]
> The GOLO 2 firmware ships in **bench-test mode**: liftoff at 12 m/s² and main parachute at 3 m. Before a real flight, comment out
> `#define BENCH_TEST` in [`config.h`](firmware/golo2/F405_GOLO2/config.h) and rebuild. GOLO 2 is still in bench testing;
> the flights so far were made with the previous board. Always fly with an independent backup recovery system.

## Hardware

| | GOLO 2 (current) |
|---|---|
| Flight MCU | STM32F405RGT6: sensors, Kalman filter, state machine, pyros |
| Telemetry MCU | STM32G071GBU6: radio, GPS, microSD |
| Sensors | LSM6DSO32 IMU (±32 g), MS5611 barometer, IIS2MDC magnetometer, MAX-M10S GNSS, INA226 power monitor |
| Radio | Ebyte E22-900M22S (SX1262), 916 MHz, up to 22 dBm |
| Storage | W25Q128 flash (16 MB) and microSD |
| Outputs | 2 pyro channels with arming stage and continuity, 4 PWM |
| Power | 7.4 to 15 V (2S or 3S LiPo) |

![GOLO 2 board architecture](docs/images/golo2/arquitectura.png)

Schematics: [GOLO 2](hardware/golo2/SCH_GOLO2_2026-11-20.pdf) · [P.E.G.A.S.I., previous board](hardware/pegasi/SCH_Schematic1_pegasi.pdf)

## Ground station

A local app with nothing to install. Download this repository, open [`ground-station/index.html`](ground-station) in desktop Chrome or Edge,
and press **Ver demostración sin hardware** to try it without a board. It shows live telemetry, and over USB it configures GOLO and tests its sensors.

| Live flight | Configuration |
|---|---|
| ![Live flight screen, demo data](docs/images/app/vuelo_en_vivo.jpg) | ![Configuration screen, demo data](docs/images/app/configurar.jpg) |
| ![Sensor test screen, demo data](docs/images/app/testeo.jpg) | ![Map screen, demo data](docs/images/app/mapa.jpg) |

## Build the firmware

1. Install Arduino IDE and the **STM32 core 2.9.0**.
2. Copy the folders inside [`libraries/`](libraries) into your `Arduino/libraries` folder.
3. Open a sketch in [`firmware/golo2/`](firmware/golo2), select its board and upload.

Board settings for each sketch are in [`firmware/README.md`](firmware/README.md).

## Repository

| Folder | Contents |
|---|---|
| [`firmware/golo2`](firmware/golo2) | GOLO 2 flight computer, telemetry MCU and ground receiver |
| [`firmware/ignitor`](firmware/ignitor) | Remote igniter over LoRa |
| [`firmware/legacy`](firmware/legacy) | LAZARUS and the first P.E.G.A.S.I. sketches |
| [`ground-station`](ground-station) | Current ground station app |
| [`ground-station-legacy`](ground-station-legacy) | Previous Python, Cesium and MATLAB station |
| [`libraries`](libraries) | Arduino libraries used, with versions and licenses |
| [`hardware`](hardware) | Schematics |
| [`docs`](docs) | User manual and images |

## Manual and firmware differences

The v2.0 manual describes some features that this firmware does not have yet:

- **Actions:** the firmware fires pyro 1 at apogee and pyro 2 at the main altitude. The 8 configurable actions per event are not implemented.
- **Flight data:** GOLO does not appear as a USB drive. Read the flash records from the app, or take the CSV log from the microSD.
- **Link phrase:** not implemented. The radio settings of GOLO and the receiver must match.
- **Sketch name:** `Main_F405` in the manual is `F405_GOLO2` here.

## License and credits

[GPL-3.0](LICENSE). The state machine and altitude estimation are based on [CATS](https://github.com/catsystems/cats-embedded) (GPL-3.0). Third-party credits are in [NOTICE.md](NOTICE.md).

Made by GOLO Labs and Laika Aerospace (IPN, ESIME Ticomán), Mexico.
