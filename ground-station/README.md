# GOLO Labs · Estación terrena (app local)

App de escritorio en HTML. No necesita internet, servidor ni instalar nada.

## Abrir

1. Descomprime la carpeta `GOLO_Estacion` donde quieras.
2. Abre `index.html` con **Google Chrome** o **Microsoft Edge** (de escritorio).
   Firefox y Safari no tienen Web Serial; ahí solo funciona la demostración.

## Estación terrena (GS_GOLO2 con RFM95W)

- En **Conexión**, deja 115200 baudios y pulsa **Conectar estación**. Chrome te pide elegir el puerto.
- La app lee el CSV que imprime GS_GOLO2 (o el viejo GS_LAZARUS). Busca la línea de encabezado
  `t_ms,state,...`; si no llega, usa el orden de columnas por defecto.
- El vuelo se graba solo al detectar el despegue (estado THRUSTING) y se cierra 10 s después de TOUCHDOWN.
  También puedes grabar a mano con el botón de Vuelo en vivo.
- Los vuelos quedan guardados en el navegador (Vuelos guardados) y se pueden descargar como CSV.

## Golo 2 por USB (F405_GOLO2)

- Conecta la Golo por USB‑C **antes de encenderla**: arranca en modo configuración y no se arma.
- Pulsa **Conectar Golo** y elige su puerto. La app manda `hello` y lee la configuración.
- **Configurar Golo**: cambia parámetros y pulsa **Guardar en la Golo** (se guardan en la W25Q128).
- **Testeo de sensores**: prueba cada chip, mini cohete con el Mahony de la Golo, continuidad,
  disparo de prueba (PYRO_EN y luego cerillo, con código de confirmación), buzzer, LED y servos.
- **Vuelos guardados**: lee o borra los registros de máximos de la flash.
- Los puertos que ya autorizaste se reconectan solos al abrir la app.

## Demostración sin hardware

**Ver demostración sin hardware** (estación) y **Demostración** (Golo) simulan las dos placas con
exactamente el mismo protocolo. Sirve para probar la interfaz antes de tener las placas.

## Depurar

- F12 abre la consola. `GOLO` tiene el estado: `GOLO.S` (estación), `GOLO.golo` (USB),
  `GOLO.onStationLine('...')` para inyectar una línea CSV a mano.
- Si no aparece el puerto: cable de datos (no solo carga), driver STM32 Virtual COM en Windows,
  y cierra el Monitor Serie de Arduino (solo un programa puede abrir el puerto).
- Si la Golo no responde: revisa que el firmware sea F405_GOLO2 y que el USB_DETE (PA15) la detecte;
  sin eso arranca en modo vuelo y no contesta comandos.

## Archivos

- `index.html`, `app.js`: la app.
- `lib/three.min.js` (r128) y `lib/cohete.js` (modelo 3D del cohete).
- `fonts/`: tipografías locales.

Después de depurar se empaqueta como .exe.
