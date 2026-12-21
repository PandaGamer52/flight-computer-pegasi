# Estación terrena anterior (VALHALLA)

La versión actual está en [`/ground-station`](../ground-station). Esta se conserva como referencia.

| Archivo | Qué es |
|---|---|
| `servidorr.py` | Servidor Python (WebSocket + serial) para `visorPrueba.html`, con lectura en vivo y guardado |
| `servidor.py` | Otra versión del servidor de `visorPrueba.html` |
| `visorPrueba.html` | Visor de vuelo con cohete 3D, gráficas y globo Cesium |
| `servidor2.py` + `visorEmpuje.html` | Banco de empuje |
| `HIL.py` | Envía un vuelo grabado por USB al F405 (hardware in the loop) |
| `apppegassi.mlapp` | Primera interfaz, en MATLAB App Designer |

Python: `pip install websockets pandas numpy scipy pyserial`

Faltan a propósito, por tamaño o licencia; agrégalos si quieres correr el visor completo:

- `javascript/apexcharts.min.js` ([ApexCharts](https://apexcharts.com) 5.10.6)
- `javascript/Cesium-1.140/` ([CesiumJS](https://cesium.com/platform/cesiumjs/)) y tu propio token en `CESIUM_TOKEN`
- `Laika_Cohete.glb` (75 MB). `cohete.STL` es el modelo ligero.
