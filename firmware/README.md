# Firmware

| Carpeta | Contenido | Estado |
|---|---|---|
| [golo2](golo2) | GOLO 2: computadora de vuelo (F405), telemetría (G071) y receptor de la estación | Actual, en pruebas de banco |
| [ignitor](ignitor) | Ignitor remoto por LoRa: placa blanca (GOLO 2) a placa negra (P.E.G.A.S.I.) | Sin probar en hardware |
| [legacy/lazarus](legacy/lazarus) | LAZARUS: firmware de la placa anterior (RFM95W) y su receptor | Anterior |
| [legacy/pegasi](legacy/pegasi) | Primeros sketches P.E.G.A.S.I. (BME280, MPU6050) | Anterior |

## Compilar

1. Instala Arduino IDE y agrega el core **STM32 2.9.0** (`https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stmicroelectronics_index.json`).
2. Copia el contenido de [`/libraries`](../libraries) a tu carpeta `Documentos/Arduino/libraries`.
3. Abre el `.ino` y elige la placa:

| Sketch | Board part number | USB support |
|---|---|---|
| `F405_*`, `GS_*`, `IGN_TX_F405`, `IGN_RX_NEGRA_F405` | Generic F405RGTx | CDC (generic Serial supersede U(S)ART) |
| `G071_*`, `IGN_TX_G071`, `IGN_RX_NEGRA_G071` | Generic G071GBUx | None |

El F405 se graba por USB en modo DFU (botón BOOT) y el G071 con ST-LINK. Los pasos con capturas están en el
[manual](../docs/GOLO_User_Manual_v2.0.pdf), sección 4.3.7. Donde el manual dice `Main_F405`, abre `golo2/F405_GOLO2`.

`FC_LABRADOR_ORIGIN` también necesita la librería oficial **SD** de Arduino (Gestor de librerías).
