import asyncio
import websockets
import json
import tkinter as tk
from tkinter import filedialog
import pandas as pd
import numpy as np
from scipy.spatial.transform import Rotation   # solo para cargar CSV
import serial
import serial.tools.list_ports

import threading
import webbrowser
import http.server
import functools
import os
import queue
import math

# ═══════════════════════════════════════════════════════════
# CONFIGURACIÓN
# ═══════════════════════════════════════════════════════════
WS_HOST         = "localhost"
WS_PORT         = 8765
HTTP_PORT       = 5500
TIEMPO_CORTE_MS = 1633929
MAX_FPS         = 30
MIN_FRAME_TIME  = 1.0 / MAX_FPS
BAUD_RATE       = 115200

# ── Tamaño máximo de la cola entre el hilo serial y asyncio.
#    Si la cola se llena (lag acumulado) los frames viejos se descartan
#    automáticamente para que el visor SIEMPRE muestre el dato más reciente.
SERIAL_QUEUE_MAXSIZE = 8

# ═══════════════════════════════════════════════════════════
# ESTADO GLOBAL
# ═══════════════════════════════════════════════════════════
clients    = set()
is_running = False
data_file  = None
serial_obj = None
play_task  = None

# Buffer de telemetría EN VIVO (lo que llega por serial/HIL).
# Cada elemento es una fila lista para escribir a CSV. El botón "save"
# del cliente vuelca esto a un archivo en la PC del servidor.
import threading
live_buffer: list = []
live_lock = threading.Lock()
LIVE_BUFFER_MAX = 200_000   # ~tope de seguridad de filas

# Cola thread-safe: el hilo lector deposita tramas ya parseadas;
# la corrutina asyncio las consume sin bloquearse nunca.
serial_queue: queue.Queue = queue.Queue(maxsize=SERIAL_QUEUE_MAXSIZE)


# ═══════════════════════════════════════════════════════════
# MATEMÁTICA DE CUATERNIONES  (sin scipy en el hot path)
# Convención: q0=w, q1=x, q2=y, q3=z  →  ZYX Euler en grados
# ═══════════════════════════════════════════════════════════
def quat_to_roll_zyx(q0: float, q1: float, q2: float, q3: float) -> float:
    """Roll (eje X) en grados — convención ZYX, idéntico a scipy ZYX."""
    sinr_cosp = 2.0 * (q0 * q1 + q2 * q3)
    cosr_cosp = 1.0 - 2.0 * (q1 * q1 + q2 * q2)
    return math.degrees(math.atan2(sinr_cosp, cosr_cosp))


# ═══════════════════════════════════════════════════════════
# SERVIDOR HTTP EMBEBIDO
# ═══════════════════════════════════════════════════════════
def iniciar_servidor_http():
    directorio = os.path.dirname(os.path.abspath(__file__))

    # Handler que desactiva la caché del navegador: así siempre se sirve
    # la última versión de visorPrueba.html sin tener que hacer Ctrl+Shift+R.
    class NoCacheHandler(http.server.SimpleHTTPRequestHandler):
        def end_headers(self):
            self.send_header("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0")
            self.send_header("Pragma", "no-cache")
            self.send_header("Expires", "0")
            super().end_headers()

    handler = functools.partial(NoCacheHandler, directory=directorio)

    class ReuseAddrServer(http.server.HTTPServer):
        allow_reuse_address = True

    httpd = ReuseAddrServer(("localhost", HTTP_PORT), handler)
    hilo = threading.Thread(target=httpd.serve_forever, daemon=True)
    hilo.start()
    print(f"  Servidor HTTP activo  →  http://localhost:{HTTP_PORT}/visorPrueba.html")


def abrir_navegador():
    import time
    def _abrir():
        time.sleep(0.8)
        webbrowser.open(f"http://localhost:{HTTP_PORT}/visorPrueba.html")
    threading.Thread(target=_abrir, daemon=True).start()


# ═══════════════════════════════════════════════════════════
# UTILIDADES CSV
# ═══════════════════════════════════════════════════════════
def abrir_dialogo_archivo():
    root = tk.Tk()
    root.withdraw()
    root.attributes("-topmost", True)
    ruta = filedialog.askopenfilename(
        title="Seleccione archivo de vuelo (.csv)",
        filetypes=[("CSV files", "*.csv"), ("All files", "*.*")],
    )
    root.destroy()
    return ruta


def cargar_csv(filepath):
    df = pd.read_csv(filepath)

    # ── Detección de formato ──
    # Formato NUEVO (telemetría guardada): t_ms, alt_m, vel_ms, lat, lon, alt_gps_m...
    # Formato VIEJO (GOLO): realTime, altitudRelativa, gpsLatitude, gpsLongitude, gpsAltitude
    es_nuevo = "alt_m" in df.columns or "t_ms" in df.columns

    if es_nuevo:
        # Normalizar nombres del formato nuevo -> nombres internos que usa el resto del código
        if "t_ms" in df.columns:
            df["realTime"] = df["t_ms"]
        if "alt_m" in df.columns:
            df["altitudRelativa"] = df["alt_m"]
        if "alt_gps_m" in df.columns:
            df["gpsAltitude"] = df["alt_gps_m"]
        # lat/lon ya vienen en grados; el visor los usa tal cual
        if "lat" in df.columns:
            df["gpsLatitude"] = df["lat"]
        if "lon" in df.columns:
            df["gpsLongitude"] = df["lon"]

    # A partir de aquí el resto del flujo es común a ambos formatos
    mascara = df["realTime"] >= TIEMPO_CORTE_MS
    # Si el corte deja todo fuera (archivo ya recortado u otro origen de tiempo),
    # no recortar el inicio: usar todo el archivo.
    idx_inicio = int(df[mascara].index[0]) if mascara.any() else 0

    alt_valida  = df.loc[idx_inicio:, "altitudRelativa"]
    if len(alt_valida) == 0:
        idx_inicio = 0
        alt_valida = df["altitudRelativa"]
    idx_apogeo  = int(alt_valida.idxmax())
    post_apogeo = df.loc[idx_apogeo:, "altitudRelativa"]
    suelo       = post_apogeo[post_apogeo < 2.0]
    idx_fin     = int(suelo.index[0]) if len(suelo) > 0 else int(df.index[-1])

    df = df.loc[idx_inicio:idx_fin].reset_index(drop=True)
    df["t"] = df["realTime"] / 1000.0
    df["t"] = df["t"] - df["t"].iloc[0]

    q = df[["q0", "q1", "q2", "q3"]].values
    rot   = Rotation.from_quat(np.column_stack([q[:, 1], q[:, 2], q[:, 3], q[:, 0]]))
    euler = rot.as_euler("ZYX", degrees=True)
    df["yaw"]   = euler[:, 0]
    df["pitch"] = euler[:, 1]
    # Usar el roll guardado si existe; si no, calcularlo del cuaternión
    if "roll" not in df.columns:
        df["roll"] = euler[:, 2]

    # Velocidad: usar la guardada (vel_ms) si existe; si no, derivarla de la altura
    dt = df["t"].diff().replace(0, 0.001).fillna(0.001)
    if "vel_ms" in df.columns:
        df["vel"] = df["vel_ms"]
    elif "vel" not in df.columns:
        df["vel"] = (df["altitudRelativa"].diff() / dt).fillna(0)

    # Asegurar columnas GPS para la trayectoria (si faltan, ceros)
    for col in ("gpsLatitude", "gpsLongitude", "gpsAltitude"):
        if col not in df.columns:
            df[col] = 0.0

    print(f"CSV cargado ({'nuevo' if es_nuevo else 'GOLO'}): {len(df)} muestras, "
          f"duración {df['t'].iloc[-1]:.1f}s")
    return df


async def broadcast(msg: dict):
    if not clients:
        return
    texto = json.dumps(msg)
    await asyncio.gather(*[c.send(texto) for c in clients.copy()], return_exceptions=True)


async def broadcast_raw(texto: str):
    """Envía texto ya serializado — evita una segunda llamada a json.dumps."""
    if not clients:
        return
    await asyncio.gather(*[c.send(texto) for c in clients.copy()], return_exceptions=True)


# ═══════════════════════════════════════════════════════════
# HILO LECTOR SERIAL  (corre fuera del event loop de asyncio)
#
# Estrategia de lectura sin bloqueo:
#   1. Esperamos hasta que haya al menos 1 byte disponible en el buffer
#      del SO usando serial.in_waiting  → sin timeout artificial.
#   2. Leemos TODOS los bytes disponibles de golpe (read_until o read).
#   3. Acumulamos en un bytearray local y extraemos líneas completas.
#   4. Parseamos la trama y la metemos en serial_queue.  Si la cola
#      está llena (el consumer está lento), hacemos get()+put() para
#      descartar el frame viejo y guardar solo el más reciente.
# ═══════════════════════════════════════════════════════════
def _hilo_lector_serial(stop_event: threading.Event):
    """
    Hilo puro (no-asyncio).  Lee el puerto serial lo más rápido posible
    y deposita dicts ya parseados en serial_queue.
    """
    buf = bytearray()

    while not stop_event.is_set():
        try:
            # Esperar bytes disponibles sin quemar CPU
            waiting = serial_obj.in_waiting
            if waiting == 0:
                # Pequeña pausa (< 1ms) para no hacer busy-wait al 100% CPU
                stop_event.wait(timeout=0.0005)
                continue

            # Leer todos los bytes disponibles de una sola vez
            chunk = serial_obj.read(waiting)
            buf.extend(chunk)

            # Extraer líneas completas del buffer
            while b"\n" in buf:
                idx  = buf.index(b"\n")
                line = buf[:idx].decode("utf-8", errors="ignore").strip()
                buf  = buf[idx + 1:]

                if not line or "t_ms" in line or "state_name" in line:
                    continue

                partes = line.split(",")
                if len(partes) < 18:
                    continue

                try:
                    t_ms       = int(partes[0])
                    state      = int(partes[1])
                    state_name = partes[2].strip()
                    q0 = float(partes[3])
                    q1 = float(partes[4])
                    q2 = float(partes[5])
                    q3 = float(partes[6])
                    ax_g    = float(partes[7])
                    gx_rads = float(partes[8])
                    alt_m   = float(partes[9])
                    vel_ms  = float(partes[10])
                    lat     = float(partes[11]) / 1e7
                    lon     = float(partes[12]) / 1e7
                    alt_gps_m = float(partes[13]) / 1000.0
                    speed_ms  = float(partes[14]) / 1000.0
                    sats      = int(partes[15])

                    # Roll calculado inline — sin scipy
                    roll = quat_to_roll_zyx(q0, q1, q2, q3)

                    # Guardar la fila en el buffer en vivo (para "save" a CSV)
                    with live_lock:
                        if len(live_buffer) < LIVE_BUFFER_MAX:
                            live_buffer.append({
                                "t_ms": t_ms,
                                "state": state,
                                "state_name": state_name,
                                "q0": q0, "q1": q1, "q2": q2, "q3": q3,
                                "roll": round(roll, 3),
                                "ax_g": ax_g,
                                "gx_rads": gx_rads,
                                "alt_m": alt_m,
                                "vel_ms": vel_ms,
                                "lat": lat, "lon": lon,
                                "alt_gps_m": alt_gps_m,
                                "speed_ms": speed_ms,
                                "sats": sats,
                            })

                    # Pre-serializar a JSON aquí, en el hilo,
                    # para no gastar tiempo del event loop en ello.
                    msg_json = json.dumps({
                        "type":       "quat",
                        "q0": q0, "q1": q1, "q2": q2, "q3": q3,
                        "roll":       roll,
                        "state":      state,
                        "state_name": state_name,
                        "gx_rads":    gx_rads,
                        "accX":       ax_g,
                        "alt":        alt_m,
                        "vel":        vel_ms,
                        "lat":        lat,
                        "lon":        lon,
                        "altGps":     alt_gps_m,
                        "speed":      speed_ms,
                        "sats":       sats,
                    })

                    # Insertar en cola descartando el frame viejo si está llena
                    if serial_queue.full():
                        try:
                            serial_queue.get_nowait()   # descarta el más viejo
                        except queue.Empty:
                            pass
                    serial_queue.put_nowait(msg_json)

                except (ValueError, IndexError):
                    pass   # línea incompleta o malformada → ignorar

        except serial.SerialException:
            break
        except Exception:
            pass   # no matar el hilo por errores esporádicos


# ═══════════════════════════════════════════════════════════
# LECTURA SERIAL EN VIVO — corrutina asyncio
# Solo gestiona ciclo de vida; la lectura la hace el hilo.
# ═══════════════════════════════════════════════════════════
async def leer_serial(puerto: str):
    global is_running, serial_obj

    try:
        serial_obj = serial.Serial(puerto, BAUD_RATE, timeout=0)  # timeout=0 → no bloqueante
        serial_obj.dtr = True
        serial_obj.rts = True
        serial_obj.reset_input_buffer()
        print(f"Conectado exitosamente al {puerto} a {BAUD_RATE} baudios.")
        await broadcast({"type": "status", "value": "serial_connected", "port": puerto})
    except Exception as e:
        print(f"Error al abrir {puerto}: {e}")
        is_running = False
        return

    # Vaciar la cola por si quedaron frames de una sesión anterior
    while not serial_queue.empty():
        try:
            serial_queue.get_nowait()
        except queue.Empty:
            break

    # Arrancar el hilo lector
    stop_event = threading.Event()
    hilo = threading.Thread(target=_hilo_lector_serial, args=(stop_event,), daemon=True)
    hilo.start()

    loop         = asyncio.get_event_loop()
    ultimo_envio = 0.0
    pending_json = None   # último JSON listo para enviar

    try:
        while is_running:
            # Drenar TODA la cola de una vez — nos quedamos con el más reciente
            try:
                while True:
                    pending_json = serial_queue.get_nowait()
            except queue.Empty:
                pass

            ahora = loop.time()
            if pending_json and (ahora - ultimo_envio) >= MIN_FRAME_TIME:
                await broadcast_raw(pending_json)
                pending_json = None
                ultimo_envio = ahora

            # Ceder control al event loop por ~5ms (ajustado a la tasa de 21ms/trama)
            await asyncio.sleep(0.005)

    finally:
        stop_event.set()
        hilo.join(timeout=1.0)
        if serial_obj and serial_obj.is_open:
            serial_obj.close()
            print(f"Puerto {puerto} cerrado de forma segura.")
        is_running = False
        await broadcast({"type": "status", "value": "serial_disconnected"})


# ═══════════════════════════════════════════════════════════
# PLAYBACK CSV (sin cambios funcionales, pequeña limpieza)
# ═══════════════════════════════════════════════════════════
async def playback_csv(df: pd.DataFrame):
    global is_running
    loop     = asyncio.get_event_loop()
    t_inicio = loop.time()
    n        = len(df)
    idx      = 0
    ultimo_envio = 0.0

    while idx < n and is_running:
        t_actual = loop.time() - t_inicio
        while idx < n and df.loc[idx, "t"] <= t_actual:
            idx += 1

        if idx > 0:
            ahora = loop.time()
            if ahora - ultimo_envio >= MIN_FRAME_TIME:
                row = df.loc[idx - 1]
                msg = {
                    "type":   "quat",
                    "q0":     float(row["q0"]),  "q1": float(row["q1"]),
                    "q2":     float(row["q2"]),  "q3": float(row["q3"]),
                    "alt":    float(row["altitudRelativa"]),
                    "vel":    float(row["vel"]),
                    "roll":   float(row["roll"]),
                    "accX":   float(row["axg"]),
                    "launch": int(row["LAUNCH"]),
                    "drogue": int(row["drogueDeployed"]),
                    "main":   int(row["mainDeployed"]),
                    "lat":    float(row["gpsLatitude"]),
                    "lon":    float(row["gpsLongitude"]),
                    "altGps": float(row["gpsAltitude"]),
                }
                await broadcast(msg)
                ultimo_envio = ahora

        await asyncio.sleep(0.005)

    is_running = False
    await broadcast({"type": "status", "value": "done"})
    print("Simulación de archivo finalizada.")


# ═══════════════════════════════════════════════════════════
# WEBSOCKET HANDLER
# ═══════════════════════════════════════════════════════════
async def handle_client(websocket):
    global clients, is_running, data_file, play_task
    clients.add(websocket)
    print(f"Cliente conectado — total: {len(clients)}")

    puertos = [p.device for p in serial.tools.list_ports.comports()]
    await websocket.send(json.dumps({"type": "com", "ports": puertos}))

    try:
        async for raw in websocket:
            try:
                cmd = json.loads(raw)
            except json.JSONDecodeError:
                continue
            tipo = cmd.get("type")

            # ── 1. Cargar CSV ──
            if tipo == "load_csv":
                ruta = await asyncio.get_event_loop().run_in_executor(None, abrir_dialogo_archivo)
                if ruta:
                    try:
                        df = await asyncio.get_event_loop().run_in_executor(None, cargar_csv, ruta)
                        data_file = df

                        df_gps = df[(df["gpsLatitude"] != 0) & (df["gpsLongitude"] != 0)]
                        traj   = df_gps[["t", "gpsLongitude", "gpsLatitude", "gpsAltitude"]].values.tolist()

                        step = max(1, len(df) // 1000)
                        df_p = df.iloc[::step]

                        # Aceleración: columna ax_g (formato nuevo) o axg (GOLO); si falta, ceros
                        if "ax_g" in df_p.columns:
                            accel = df_p["ax_g"].round(2).tolist()
                        elif "axg" in df_p.columns:
                            accel = df_p["axg"].round(2).tolist()
                        else:
                            accel = [0.0] * len(df_p)

                        await websocket.send(json.dumps({
                            "type": "file_loaded",
                            "time": df_p["t"].round(2).tolist(),
                            "alt":  df_p["altitudRelativa"].round(1).tolist(),
                            "vel":  df_p["vel"].round(1).tolist(),
                            "accel": accel,
                            "roll": df_p["roll"].round(1).tolist(),
                            "traj": traj
                        }))
                    except Exception as e:
                        await websocket.send(json.dumps({"type": "error", "message": str(e)}))

            # ── 2. Iniciar Simulación de Archivo ──
            elif tipo == "start_sim":
                if data_file is not None and not is_running:
                    is_running = True
                    with live_lock:
                        live_buffer.clear()
                    play_task  = asyncio.create_task(playback_csv(data_file))
                    await broadcast({"type": "status", "value": "running"})

            elif tipo == "stop_sim":
                is_running = False
                if play_task:
                    play_task.cancel()
                await broadcast({"type": "status", "value": "stopped"})

            # ── 3. Toggle (Conectar Hardware Serial) ──
            elif tipo == "toggle":
                if cmd.get("value") and not is_running:
                    puerto = cmd.get("port", "")
                    if puerto:
                        is_running = True
                        # Nueva corrida: vaciar el buffer de telemetría
                        with live_lock:
                            live_buffer.clear()
                        print(f"Iniciando telemetría en el puerto {puerto}...")
                        asyncio.create_task(leer_serial(puerto))
                else:
                    is_running = False

            # ── 4. Refrescar Puertos COM ──
            elif tipo == "refresh_ports":
                puertos = [p.device for p in serial.tools.list_ports.comports()]
                await websocket.send(json.dumps({"type": "com", "ports": puertos}))

            # ── 5. Guardar CSV ──
            elif tipo == "save":
                import datetime, os
                # Copia atómica del buffer en vivo
                with live_lock:
                    filas = list(live_buffer)

                if filas:
                    # Telemetría en vivo (serial / HIL) recibida en esta corrida
                    ts = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
                    nombre = f"vuelo_{ts}.csv"
                    try:
                        df_out = pd.DataFrame(filas)
                        await asyncio.get_event_loop().run_in_executor(
                            None, lambda: df_out.to_csv(nombre, index=False)
                        )
                        ruta_abs = os.path.abspath(nombre)
                        print(f"[SAVE] {len(filas)} filas guardadas en {ruta_abs}")
                        await websocket.send(json.dumps({
                            "type": "saved",
                            "ok": True,
                            "rows": len(filas),
                            "file": nombre,
                            "path": ruta_abs,
                        }))
                    except Exception as e:
                        print(f"[SAVE] Error: {e}")
                        await websocket.send(json.dumps({
                            "type": "saved", "ok": False, "message": str(e)
                        }))
                elif data_file is not None:
                    # Sin telemetría en vivo: respaldar el CSV cargado (comportamiento previo)
                    nombre = "vuelo_descargado.csv"
                    try:
                        await asyncio.get_event_loop().run_in_executor(
                            None, lambda: data_file.to_csv(nombre, index=False)
                        )
                        print(f"Archivo guardado exitosamente como {nombre}")
                        await websocket.send(json.dumps({
                            "type": "saved", "ok": True,
                            "rows": int(len(data_file)), "file": nombre,
                            "path": os.path.abspath(nombre),
                        }))
                    except Exception as e:
                        await websocket.send(json.dumps({
                            "type": "saved", "ok": False, "message": str(e)
                        }))
                else:
                    await websocket.send(json.dumps({
                        "type": "saved", "ok": False,
                        "message": "No hay datos para guardar"
                    }))

    except websockets.exceptions.ConnectionClosed:
        pass
    finally:
        clients.discard(websocket)


# ═══════════════════════════════════════════════════════════
# MAIN
# ═══════════════════════════════════════════════════════════
async def main():
    print("=" * 50)
    print("  Laika Aerospace — Ground Station")
    print("=" * 50)
    iniciar_servidor_http()
    abrir_navegador()
    print(f"  WebSocket activo      →  ws://localhost:{WS_PORT}")
    print("=" * 50)
    print("  Presiona Ctrl+C para cerrar todo.")
    print("=" * 50)

    async with websockets.serve(handle_client, WS_HOST, WS_PORT):
        await asyncio.Future()


if __name__ == "__main__":
    asyncio.run(main())