import asyncio
import websockets
import json
import tkinter as tk
from tkinter import filedialog
import pandas as pd
import numpy as np
from scipy.spatial.transform import Rotation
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
MAX_FPS         = 30
MIN_FRAME_TIME  = 1.0 / MAX_FPS
BAUD_RATE       = 115200
SERIAL_QUEUE_MAXSIZE = 8

# ═══════════════════════════════════════════════════════════
# ESTADO GLOBAL
# ═══════════════════════════════════════════════════════════
clients    = set()
is_running = False
data_file  = None
serial_obj = None
play_task  = None

live_buffer: list = []
live_lock = threading.Lock()
LIVE_BUFFER_MAX = 200_000

serial_queue: queue.Queue = queue.Queue(maxsize=SERIAL_QUEUE_MAXSIZE)

# ═══════════════════════════════════════════════════════════
# SERVIDOR HTTP EMBEBIDO
# ═══════════════════════════════════════════════════════════
def iniciar_servidor_http():
    directorio = os.path.dirname(os.path.abspath(__file__))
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
    df["t"] = df["t_ms"] / 1000.0 if "t_ms" in df.columns else df.index
    return df

async def broadcast(msg: dict):
    if not clients: return
    texto = json.dumps(msg)
    await asyncio.gather(*[c.send(texto) for c in clients.copy()], return_exceptions=True)

async def broadcast_raw(texto: str):
    if not clients: return
    await asyncio.gather(*[c.send(texto) for c in clients.copy()], return_exceptions=True)

# ═══════════════════════════════════════════════════════════
# LECTURA SERIAL: AHORA SOLO CUATERNIONES Y ROLL
# ═══════════════════════════════════════════════════════════
def _hilo_lector_serial(stop_event: threading.Event):
    buf = bytearray()
    while not stop_event.is_set():
        try:
            waiting = serial_obj.in_waiting
            if waiting == 0:
                stop_event.wait(timeout=0.0005)
                continue

            chunk = serial_obj.read(waiting)
            buf.extend(chunk)

            while b"\n" in buf:
                idx  = buf.index(b"\n")
                line = buf[:idx].decode("utf-8", errors="ignore").strip()
                buf  = buf[idx + 1:]

                if not line or "t_ms" in line:
                    continue

                partes = line.split(",")
                # FORMATO: t_ms,state,state_name,q0,q1,q2,q3,ax_g,gx_rads,
                #          alt_m,vel_ms,lat,lon,alt_gps_mm,speed_mms,sats,
                #          rssi,snr,gs_lat,gs_lon,gs_sats
                if len(partes) < 18:
                    continue

                try:
                    t_ms       = int(partes[0])
                    state      = int(partes[1])
                    state_name = partes[2]
                    q0         = float(partes[3])
                    q1         = float(partes[4])
                    q2         = float(partes[5])
                    q3         = float(partes[6])
                    ax_g       = float(partes[7])
                    gx_rads    = float(partes[8])
                    alt_m      = float(partes[9])
                    vel_ms     = float(partes[10])
                    lat        = int(partes[11])
                    lon        = int(partes[12])
                    alt_gps_mm = int(partes[13])
                    speed_mms  = int(partes[14])
                    sats       = int(partes[15])
                    rssi       = float(partes[16])
                    snr        = float(partes[17])

                    # GPS de la estación terrena (columnas 18-20, opcionales)
                    gs_lat  = int(partes[18])   if len(partes) > 18 else 0
                    gs_lon  = int(partes[19])   if len(partes) > 19 else 0
                    gs_sats = int(partes[20])   if len(partes) > 20 else 0

                    # Convertir coords de 1e-7 grados a grados decimales
                    lat_deg     = lat / 1e7
                    lon_deg     = lon / 1e7
                    gs_lat_deg  = gs_lat / 1e7
                    gs_lon_deg  = gs_lon / 1e7

                    with live_lock:
                        if len(live_buffer) < LIVE_BUFFER_MAX:
                            live_buffer.append({
                                "t_ms": t_ms, "state": state,
                                "q0": q0, "q1": q1, "q2": q2, "q3": q3,
                                "ax_g": round(ax_g, 3), "gx_rads": round(gx_rads, 3),
                                "alt": round(alt_m, 2), "vel": round(vel_ms, 3),
                                "lat": round(lat_deg, 7), "lon": round(lon_deg, 7),
                                "alt_gps_mm": alt_gps_mm, "sats": sats,
                                "rssi": rssi, "snr": snr,
                                "gs_lat": round(gs_lat_deg, 7),
                                "gs_lon": round(gs_lon_deg, 7),
                                "gs_sats": gs_sats,
                            })

                    msg_json = json.dumps({
                        "type": "quat",
                        "q0": q0, "q1": q1, "q2": q2, "q3": q3,
                        "state": state, "state_name": state_name,
                        "accX": ax_g, "gx_rads": gx_rads,
                        "alt": alt_m, "vel": vel_ms,
                        "lat": lat_deg, "lon": lon_deg,
                        "altGps": alt_gps_mm / 1000.0,
                        "sats": sats, "rssi": rssi, "snr": snr,
                        "roll": 0,
                        "gs_lat": gs_lat_deg, "gs_lon": gs_lon_deg,
                        "gs_sats": gs_sats,
                    })

                    if serial_queue.full():
                        try: serial_queue.get_nowait()
                        except queue.Empty: pass
                    serial_queue.put_nowait(msg_json)

                except (ValueError, IndexError):
                    pass
        except serial.SerialException:
            break
        except Exception:
            pass

async def leer_serial(puerto: str):
    global is_running, serial_obj
    try:
        serial_obj = serial.Serial(puerto, BAUD_RATE, timeout=0)
        serial_obj.dtr = True
        serial_obj.rts = True
        serial_obj.reset_input_buffer()
        await broadcast({"type": "status", "value": "serial_connected", "port": puerto})
    except Exception as e:
        print(f"Error: {e}")
        is_running = False
        return

    while not serial_queue.empty():
        try: serial_queue.get_nowait()
        except queue.Empty: break

    stop_event = threading.Event()
    hilo = threading.Thread(target=_hilo_lector_serial, args=(stop_event,), daemon=True)
    hilo.start()

    loop = asyncio.get_event_loop()
    ultimo_envio = 0.0
    pending_json = None

    try:
        while is_running:
            try:
                while True: pending_json = serial_queue.get_nowait()
            except queue.Empty:
                pass

            ahora = loop.time()
            if pending_json and (ahora - ultimo_envio) >= MIN_FRAME_TIME:
                await broadcast_raw(pending_json)
                pending_json = None
                ultimo_envio = ahora
            await asyncio.sleep(0.005)
    finally:
        stop_event.set()
        hilo.join(timeout=1.0)
        if serial_obj and serial_obj.is_open:
            serial_obj.close()
        is_running = False
        await broadcast({"type": "status", "value": "serial_disconnected"})

async def playback_csv(df: pd.DataFrame):
    global is_running
    loop = asyncio.get_event_loop()
    t_inicio = loop.time()
    n = len(df)
    idx = 0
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
                    "type": "quat",
                    "q0": float(row.get("q0", 1)), "q1": float(row.get("q1", 0)),
                    "q2": float(row.get("q2", 0)), "q3": float(row.get("q3", 0)),
                    "state": int(row.get("state", 0)),
                    "state_name": str(row.get("state_name", "")),
                    "accX": float(row.get("ax_g", 0)),
                    "gx_rads": float(row.get("gx_rads", 0)),
                    "alt": float(row.get("alt_m", row.get("alt", 0))),
                    "vel": float(row.get("vel_ms", row.get("vel", 0))),
                    "lat": float(row.get("lat", 0)),
                    "lon": float(row.get("lon", 0)),
                    "altGps": float(row.get("alt_gps_mm", 0)) / 1000.0,
                    "sats": int(row.get("sats", 0)),
                    "roll": float(row.get("roll", 0)),
                    "gs_lat": float(row.get("gs_lat", 0)),
                    "gs_lon": float(row.get("gs_lon", 0)),
                    "gs_sats": int(row.get("gs_sats", 0)),
                }
                await broadcast(msg)
                ultimo_envio = ahora
        await asyncio.sleep(0.005)

    is_running = False
    await broadcast({"type": "status", "value": "done"})

async def handle_client(websocket):
    global clients, is_running, data_file, play_task
    clients.add(websocket)
    puertos = [p.device for p in serial.tools.list_ports.comports()]
    await websocket.send(json.dumps({"type": "com", "ports": puertos}))

    try:
        async for raw in websocket:
            try: cmd = json.loads(raw)
            except json.JSONDecodeError: continue
            tipo = cmd.get("type")

            if tipo == "load_csv":
                ruta = await asyncio.get_event_loop().run_in_executor(None, abrir_dialogo_archivo)
                if ruta:
                    try:
                        df = await asyncio.get_event_loop().run_in_executor(None, cargar_csv, ruta)
                        data_file = df
                        await websocket.send(json.dumps({"type": "file_loaded"}))
                    except Exception as e:
                        await websocket.send(json.dumps({"type": "error", "message": str(e)}))

            elif tipo == "start_sim":
                if data_file is not None and not is_running:
                    is_running = True
                    play_task = asyncio.create_task(playback_csv(data_file))
                    await broadcast({"type": "status", "value": "running"})

            elif tipo == "stop_sim":
                is_running = False
                if play_task: play_task.cancel()
                await broadcast({"type": "status", "value": "stopped"})

            elif tipo == "toggle":
                if cmd.get("value") and not is_running:
                    puerto = cmd.get("port", "")
                    if puerto:
                        is_running = True
                        with live_lock: live_buffer.clear()
                        asyncio.create_task(leer_serial(puerto))
                else:
                    is_running = False

            elif tipo == "refresh_ports":
                puertos = [p.device for p in serial.tools.list_ports.comports()]
                await websocket.send(json.dumps({"type": "com", "ports": puertos}))

            elif tipo == "save":
                import datetime, os
                with live_lock: filas = list(live_buffer)
                if filas:
                    ts = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
                    nombre = f"vuelo_{ts}.csv"
                    try:
                        df_out = pd.DataFrame(filas)
                        await asyncio.get_event_loop().run_in_executor(None, lambda: df_out.to_csv(nombre, index=False))
                        await websocket.send(json.dumps({"type": "saved", "ok": True, "file": nombre}))
                    except Exception as e:
                        await websocket.send(json.dumps({"type": "saved", "ok": False, "message": str(e)}))

    except websockets.exceptions.ConnectionClosed:
        pass
    finally:
        clients.discard(websocket)

async def main():
    iniciar_servidor_http()
    abrir_navegador()
    async with websockets.serve(handle_client, WS_HOST, WS_PORT):
        await asyncio.Future()

if __name__ == "__main__":
    asyncio.run(main())