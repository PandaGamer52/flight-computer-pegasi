# Ignitor remoto GOLO (4 códigos)

| Sketch | Placa | MCU (Arduino, STM32 core 2.9.0) | Qué hace |
|---|---|---|---|
| IGN_TX_F405 | Blanca (Golo 2) | Generic F405RGTx, USB CDC | Lee KEY (SW2, PC10). Mantener 1 s manda el "1" al G071 por UART |
| IGN_TX_G071 | Blanca (Golo 2) | Generic G071GBUx | Transmite el 1 por la E22 y espera ACK; reintenta hasta 5 veces |
| IGN_RX_NEGRA_G071 | Negra (P.E.G.A.S.I.) | Generic G071GBUx | RFM95W (CS PA0, RST PA11, DIO0 PB0, SPI PA1/PA6/PA7) recibe el 1, lo pasa al F405 por UART y responde ACK cuando el F405 confirma |
| IGN_RX_NEGRA_F405 | Negra (P.E.G.A.S.I.) | Generic F405RGTx, USB CDC | Recibe el 1 por UART y pone PB8 y PB9 en ALTO 500 ms (y los LED PYRO PB1/PB0) |

Librerías: RadioLib 7.7.1 y Adafruit NeoPixel 1.15.5 (las de libraries.zip).

## Enlace
- LoRa 915 MHz, BW 500, SF7, CR 4/5, sync privado 0x12, preámbulo 8 (igual que empuje_presion).
- Paquete de 8 bytes: magic 0xC3, cmd 0x01 (el "1"), id, clave de 32 bits (`CMD_KEY`, ver abajo). ACK: mismo paquete con magic 0xA5.
- UART entre micros: 460800, trama BB 66 len datos crc8 (igual que antes). PA10/PA9 en el F405, PB7/PB6 en el G071.
- Cada pulsación lleva un id nuevo. Los reintentos usan el mismo id y la negra no vuelve a disparar.

## Indicadores
- Blanca: verde = listo, rojo = G071 o radio sin responder, ámbar parpadeando = manteniendo KEY,
  blanco = enviado, azul + pitido agudo = la negra confirmó, rojo + pitido grave = sin confirmación.
- Negra: WS2812 (PB10) verde = listo, blanco = PB8/PB9 en alto. LED TELEM del G071 (PB5): fijo = listo, lento = F405 no contesta, rápido = falla de radio.

## Ajustes
- `HOLD_MS` (IGN_TX_F405): tiempo de KEY, 1000 ms.
- `FIRE_MS` (IGN_RX_NEGRA_F405): tiempo en alto, 500 ms.
- La negra no tiene PYRO_EN: PB7 es PWM1 y no se toca.

## Clave del enlace (obligatorio)

En los 4 sketches, `CMD_KEY` viene en 0 y no compila hasta que la cambies. Elige un número de 32 bits distinto de 0,
pon **el mismo en los 4** y no lo publiques: la negra dispara con cualquier paquete que traiga la clave correcta.
La clave viaja sin cifrar por radio, así que evita interferencias accidentales, pero no detiene a alguien que grabe y copie el paquete.

**Seguridad:** estos sketches encienden pirotecnia a distancia. Prueba primero sin cerillos y con LED o multímetro.
No se han probado todavía en hardware.
