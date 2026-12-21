import asyncio
import websockets
import json
import tkinter as tk
from tkinter import filedialog
import pandas as pd

import serial
import serial.tools.list_ports

import threading
import webbrowser
import http.server
import functools
import os
import queue

# ═══════════════════════════════════════════════════════════
# CONFIGURACIÓN
# ═══════════════════════════════════════════════════════════
WS_HOST        = "localhost"
WS_PORT        = 8765
HTTP_PORT      = 5500
HTML_FILE      = "visorEmpuje.html"
MAX_FPS        = 60
MIN_FRAME_TIME = 1.0 / MAX_FPS
BAUD_RATE      = 115200

# Baudios del enlace de ignición (puede ser distinto al de telemetría).
IGNITION_BAUD  = 115200
# Byte que se envía para disparar la ignición ('1' ASCII = 0x31).
IGNITION_BYTE  = b"1"

# Banda de empuje (kg) considerada "cero" al recortar el arranque del CSV.
THRUST_ZERO_BAND_KG = 5.0

# Tamaño máximo de la cola entre el hilo serial y asyncio.
SERIAL_QUEUE_MAXSIZE = 256

# ═══════════════════════════════════════════════════════════
# ESTADO GLOBAL
# ═══════════════════════════════════════════════════════════
clients    = set()
is_running = False
data_file  = None      # DataFrame del CSV cargado (columnas: t_s, thrust_kg, psi)
serial_obj = None      # Puerto de TELEMETRÍA (RX)
play_task  = None

# Puerto de IGNICIÓN (TX) — independiente del de telemetría.
serial_tx      = None
serial_tx_port = None
serial_tx_lock = threading.Lock()

# Buffer de telemetría EN VIVO (lo que llega por serial).
# Cada elemento es una fila lista para escribir a CSV: {t_s, thrust_kg, psi}.
live_buffer: list = []
live_lock = threading.Lock()
LIVE_BUFFER_MAX = 500_000

# t_ms de la primera muestra de la corrida actual (para tiempo relativo).
run_t0_ms = None
run_t0_lock = threading.Lock()

# Cola thread-safe: el hilo lector deposita tramas ya parseadas;
# la corrutina asyncio las consume sin bloquearse nunca.
serial_queue: "queue.Queue" = queue.Queue(maxsize=SERIAL_QUEUE_MAXSIZE)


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
    print(f"  Servidor HTTP activo  ->  http://localhost:{HTTP_PORT}/{HTML_FILE}")


def abrir_navegador():
    import time
    def _abrir():
        time.sleep(0.8)
        webbrowser.open(f"http://localhost:{HTTP_PORT}/{HTML_FILE}")
    threading.Thread(target=_abrir, daemon=True).start()


# ═══════════════════════════════════════════════════════════
# IGNICIÓN — ESCRITURA DEL '1' POR UN PUERTO COM INDEPENDIENTE
#
# El navegador NUNCA toca el serial: solo manda {"type":"ignition"}
# por WebSocket. Aquí decidimos por qué puerto sale el byte.
#
#   · Si el puerto de ignición es DISTINTO al de telemetría, se abre
#     un handle propio (serial_tx). Son descriptores independientes
#     del sistema operativo: el hilo lector de RX y este write() no
#     compiten entre sí.
#   · Si coincide con el puerto de telemetría ya abierto, se escribe
#     sobre ese mismo handle (el serial es full-duplex).
# ═══════════════════════════════════════════════════════════
def _abrir_puerto_ignicion(puerto: str):
    """Abre (o reutiliza) el puerto de ignición. Devuelve el objeto Serial."""
    global serial_tx, serial_tx_port

    # Caso 1: es el MISMO puerto que la telemetría y ya está abierto.
    if serial_obj is not None and serial_obj.is_open and serial_obj.port == puerto:
        return serial_obj

    # Caso 2: ya tenemos ese puerto TX abierto -> reutilizar.
    if serial_tx is not None and serial_tx.is_open and serial_tx_port == puerto:
        return serial_tx

    # Caso 3: había otro puerto TX abierto -> cerrarlo.
    if serial_tx is not None and serial_tx.is_open:
        try:
            serial_tx.close()
        except Exception:
            pass

    # Caso 4: abrir uno nuevo.
    serial_tx = serial.Serial(puerto, IGNITION_BAUD, timeout=0, write_timeout=1)
    serial_tx_port = puerto
    print(f"[IGNICIÓN] Puerto TX abierto: {puerto} @ {IGNITION_BAUD} baudios")
    return serial_tx


def _enviar_ignicion_bloqueante(puerto: str):
    """Escribe el byte de ignición. Corre en executor (no bloquea el loop)."""
    with serial_tx_lock:
        s = _abrir_puerto_ignicion(puerto)
        s.write(IGNITION_BYTE)
        s.flush()
    return True


def cerrar_puerto_ignicion():
    global serial_tx, serial_tx_port
    with serial_tx_lock:
        if serial_tx is not None and serial_tx.is_open:
            try:
                serial_tx.close()
                print(f"[IGNICIÓN] Puerto TX {serial_tx_port} cerrado.")
            except Exception:
                pass
        serial_tx = None
        serial_tx_port = None


# ═══════════════════════════════════════════════════════════
# UTILIDADES CSV
# ═══════════════════════════════════════════════════════════
def abrir_dialogo_archivo():
    root = tk.Tk()
    root.withdraw()
    root.attributes("-topmost", True)
    ruta = filedialog.askopenfilename(
        title="Seleccione archivo de ensayo (.csv)",
        filetypes=[("CSV files", "*.csv"), ("All files", "*.*")],
    )
    root.destroy()
    return ruta


def cargar_csv(filepath):
    """
    Carga un CSV de ensayo. Acepta nombres de columna flexibles:
      tiempo   : t_s | t | tiempo | time | t_ms (se divide entre 1000)
      empuje   : thrust_kg | thrust | empuje | empuje_kg | kg | fuerza
      presión  : psi | presion | presión | pressure | p_psi   (OPCIONAL)
    Devuelve un DataFrame con columnas normalizadas: t_s, thrust_kg, psi.
    """
    df = pd.read_csv(filepath)
    cols = {c.lower().strip(): c for c in df.columns}

    # ── Columna de tiempo ──
    t_col = None
    for name in ("t_s", "t", "tiempo", "time"):
        if name in cols:
            t_col = cols[name]
            df["t_s"] = pd.to_numeric(df[t_col], errors="coerce")
            break
    if t_col is None and "t_ms" in cols:
        df["t_s"] = pd.to_numeric(df[cols["t_ms"]], errors="coerce") / 1000.0
        t_col = cols["t_ms"]
    if t_col is None:
        df["t_s"] = range(len(df))

    # ── Columna de empuje ──
    thr_col = None
    for name in ("thrust_kg", "thrust", "empuje_kg", "empuje", "kg", "fuerza", "force"):
        if name in cols:
            thr_col = cols[name]
            df["thrust_kg"] = pd.to_numeric(df[thr_col], errors="coerce")
            break
    if thr_col is None:
        raise ValueError("No se encontró columna de empuje (thrust_kg / empuje).")

    # ── Columna de presión (opcional) ──
    psi_col = None
    for name in ("psi", "presion", "presión", "pressure", "p_psi", "presion_psi"):
        if name in cols:
            psi_col = cols[name]
            df["psi"] = pd.to_numeric(df[psi_col], errors="coerce")
            break
    if psi_col is None:
        df["psi"] = 0.0

    df = df[["t_s", "thrust_kg", "psi"]].dropna(subset=["t_s", "thrust_kg"])
    df["psi"] = df["psi"].fillna(0.0)
    df = df.reset_index(drop=True)
    if len(df) == 0:
        raise ValueError("El archivo no contiene datos válidos.")
    df["t_s"] = df["t_s"] - df["t_s"].iloc[0]

    print(f"CSV cargado: {len(df)} muestras, duración {df['t_s'].iloc[-1]:.2f} s, "
          f"empuje máx {df['thrust_kg'].max():.2f} kg, presión máx {df['psi'].max():.1f} psi")
    return df


def recortar_ceros_iniciales(filas):
    """
    Elimina las filas iniciales con empuje dentro de ±THRUST_ZERO_BAND_KG
    (ruido/tara antes de la ignición) hasta la primera que supera el umbral,
    y reancla el tiempo a 0. filas: list de {"t_s", "thrust_kg", "psi"}.
    """
    start = None
    for i, f in enumerate(filas):
        if abs(f["thrust_kg"]) > THRUST_ZERO_BAND_KG:
            start = i
            break
    # None: nunca superó el umbral · 0: ya arranca con empuje -> no recortar
    if start is None or start == 0:
        return filas
    t0 = filas[start]["t_s"]
    return [
        {
            "t_s": round(f["t_s"] - t0, 4),
            "thrust_kg": f["thrust_kg"],
            "psi": f.get("psi", 0.0),
        }
        for f in filas[start:]
    ]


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
# Trama serial esperada (texto, una por línea):
#     t_ms,empuje_kg,psi
# Ejemplo:  1523,12.45,320.8
# Si solo llegan DOS campos (t_ms,empuje) se asume psi = 0 —
# compatible con el firmware anterior.
# ═══════════════════════════════════════════════════════════
def _hilo_lector_serial(stop_event: threading.Event):
    global run_t0_ms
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

                # Saltar líneas vacías o encabezados
                if not line:
                    continue
                low = line.lower()
                if ("t_ms" in low or "thrust" in low or "empuje" in low
                        or "psi" in low or "presion" in low):
                    continue

                partes = line.replace(";", ",").split(",")
                if len(partes) < 2:
                    continue

                try:
                    t_ms   = float(partes[0])
                    thrust = float(partes[1])
                except (ValueError, IndexError):
                    continue

                # Tercer campo: presión en psi (opcional)
                psi = 0.0
                if len(partes) >= 3:
                    try:
                        psi = float(partes[2])
                    except (ValueError, IndexError):
                        psi = 0.0

                # Tiempo relativo al inicio de la corrida (en segundos)
                with run_t0_lock:
                    if run_t0_ms is None:
                        run_t0_ms = t_ms
                    t_s = (t_ms - run_t0_ms) / 1000.0
                if t_s < 0:
                    t_s = 0.0

                # Guardar la fila para el botón "save"
                with live_lock:
                    if len(live_buffer) < LIVE_BUFFER_MAX:
                        live_buffer.append({
                            "t_s": round(t_s, 4),
                            "thrust_kg": round(thrust, 4),
                            "psi": round(psi, 3),
                        })

                # Pre-serializar a JSON en el hilo
                msg_json = json.dumps({
                    "type":   "data",
                    "t":      round(t_s, 4),
                    "thrust": round(thrust, 4),
                    "psi":    round(psi, 3),
                })

                # Insertar en cola; si está llena, descartar la más vieja
                if serial_queue.full():
                    try:
                        serial_queue.get_nowait()
                    except queue.Empty:
                        pass
                serial_queue.put_nowait(msg_json)

        except serial.SerialException:
            break
        except Exception:
            pass


# ═══════════════════════════════════════════════════════════
# LECTURA SERIAL EN VIVO — corrutina asyncio
# ═══════════════════════════════════════════════════════════
async def leer_serial(puerto: str):
    global is_running, serial_obj, run_t0_ms

    try:
        serial_obj = serial.Serial(puerto, BAUD_RATE, timeout=0)
        serial_obj.dtr = True
        serial_obj.rts = True
        serial_obj.reset_input_buffer()
        print(f"Conectado exitosamente al {puerto} a {BAUD_RATE} baudios.")
        await broadcast({"type": "status", "value": "serial_connected", "port": puerto})
    except Exception as e:
        print(f"Error al abrir {puerto}: {e}")
        is_running = False
        await broadcast({"type": "error", "message": f"No se pudo abrir {puerto}: {e}"})
        return

    # Reiniciar referencia de tiempo y vaciar la cola
    with run_t0_lock:
        run_t0_ms = None
    while not serial_queue.empty():
        try:
            serial_queue.get_nowait()
        except queue.Empty:
            break

    stop_event = threading.Event()
    hilo = threading.Thread(target=_hilo_lector_serial, args=(stop_event,), daemon=True)
    hilo.start()

    loop         = asyncio.get_event_loop()
    ultimo_envio = 0.0

    try:
        while is_running:
            # Drenar TODA la cola — para un ensayo de empuje queremos
            # cada muestra (la curva debe ser fiel), no solo la más reciente.
            frames = []
            try:
                while True:
                    frames.append(serial_queue.get_nowait())
            except queue.Empty:
                pass

            ahora = loop.time()
            if frames and (ahora - ultimo_envio) >= MIN_FRAME_TIME:
                for fj in frames:
                    await broadcast_raw(fj)
                ultimo_envio = ahora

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
# REPRODUCCIÓN DE CSV (replay del archivo cargado, en vivo)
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
        # Enviar todas las muestras cuyo tiempo ya "ocurrió"
        nuevos = []
        while idx < n and float(df.loc[idx, "t_s"]) <= t_actual:
            nuevos.append(json.dumps({
                "type":   "data",
                "t":      float(df.loc[idx, "t_s"]),
                "thrust": float(df.loc[idx, "thrust_kg"]),
                "psi":    float(df.loc[idx, "psi"]),
            }))
            idx += 1

        ahora = loop.time()
        if nuevos and (ahora - ultimo_envio) >= MIN_FRAME_TIME:
            for fj in nuevos:
                await broadcast_raw(fj)
            ultimo_envio = ahora

        await asyncio.sleep(0.005)

    is_running = False
    await broadcast({"type": "status", "value": "done"})
    print("Reproducción de archivo finalizada.")


# ═══════════════════════════════════════════════════════════
# WEBSOCKET HANDLER
# ═══════════════════════════════════════════════════════════
async def handle_client(websocket):
    global clients, is_running, data_file, play_task, run_t0_ms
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

                        # Submuestreo para no enviar miles de puntos a la gráfica estática
                        step = max(1, len(df) // 2000)
                        df_p = df.iloc[::step]

                        await websocket.send(json.dumps({
                            "type":   "file_loaded",
                            "time":   df_p["t_s"].round(3).tolist(),
                            "thrust": df_p["thrust_kg"].round(3).tolist(),
                            "psi":    df_p["psi"].round(2).tolist(),
                        }))
                    except Exception as e:
                        await websocket.send(json.dumps({"type": "error", "message": str(e)}))

            # ── 2. Reproducir el archivo cargado en vivo ──
            elif tipo == "start_sim":
                if data_file is not None and not is_running:
                    is_running = True
                    with live_lock:
                        live_buffer.clear()
                    with run_t0_lock:
                        run_t0_ms = None
                    play_task = asyncio.create_task(playback_csv(data_file))
                    await broadcast({"type": "status", "value": "running"})

            elif tipo == "stop_sim":
                is_running = False
                if play_task:
                    play_task.cancel()
                await broadcast({"type": "status", "value": "stopped"})

            # ── 3. Toggle (Conectar Hardware Serial — TELEMETRÍA) ──
            elif tipo == "toggle":
                if cmd.get("value") and not is_running:
                    puerto = cmd.get("port", "")
                    if puerto:
                        is_running = True
                        with live_lock:
                            live_buffer.clear()
                        print(f"Iniciando ensayo en el puerto {puerto}...")
                        asyncio.create_task(leer_serial(puerto))
                else:
                    is_running = False

            # ── 4. Refrescar Puertos COM ──
            elif tipo == "refresh_ports":
                puertos = [p.device for p in serial.tools.list_ports.comports()]
                await websocket.send(json.dumps({"type": "com", "ports": puertos}))

            # ── 5. IGNICIÓN — enviar el '1' por el puerto TX seleccionado ──
            elif tipo == "ignition":
                puerto_tx = (cmd.get("port") or "").strip()
                if not puerto_tx:
                    await broadcast({
                        "type": "ignition", "ok": False,
                        "message": "No hay puerto de ignición seleccionado",
                    })
                else:
                    try:
                        await asyncio.get_event_loop().run_in_executor(
                            None, _enviar_ignicion_bloqueante, puerto_tx
                        )
                        print(f"[IGNICIÓN] '1' enviado por {puerto_tx}")
                        # Se avisa a TODOS los clientes: aquí arranca la ventana
                        # de métricas (empuje máx · impulso · duración).
                        await broadcast({
                            "type": "ignition", "ok": True, "port": puerto_tx,
                        })
                    except Exception as e:
                        print(f"[IGNICIÓN] Error al escribir en {puerto_tx}: {e}")
                        await broadcast({
                            "type": "ignition", "ok": False,
                            "message": f"{puerto_tx}: {e}",
                        })

            # ── 6. Guardar CSV (3 columnas: t_s, thrust_kg, psi) ──
            elif tipo == "save":
                import datetime
                with live_lock:
                    filas = list(live_buffer)
                # Limpiar el empuje ~0 del arranque (±5 kg) y reanclar el tiempo
                filas = recortar_ceros_iniciales(filas)

                if filas:
                    ts = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
                    nombre = f"ensayo_{ts}.csv"
                    try:
                        df_out = pd.DataFrame(filas, columns=["t_s", "thrust_kg", "psi"])
                        await asyncio.get_event_loop().run_in_executor(
                            None, lambda: df_out.to_csv(nombre, index=False)
                        )
                        ruta_abs = os.path.abspath(nombre)
                        print(f"[SAVE] {len(filas)} filas guardadas en {ruta_abs}")
                        await websocket.send(json.dumps({
                            "type": "saved", "ok": True,
                            "rows": len(filas), "file": nombre, "path": ruta_abs,
                        }))
                    except Exception as e:
                        print(f"[SAVE] Error: {e}")
                        await websocket.send(json.dumps({
                            "type": "saved", "ok": False, "message": str(e)
                        }))
                elif data_file is not None:
                    nombre = "ensayo_descargado.csv"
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
    print("  Laika Aerospace — Banco de Empuje")
    print("=" * 50)
    iniciar_servidor_http()
    abrir_navegador()
    print(f"  WebSocket activo      ->  ws://localhost:{WS_PORT}")
    print("  Telemetría: t_ms,empuje_kg,psi")
    print("  Ignición  : puerto COM independiente (byte '1')")
    print("=" * 50)
    print("  Presiona Ctrl+C para cerrar todo.")
    print("=" * 50)

    async with websockets.serve(handle_client, WS_HOST, WS_PORT):
        await asyncio.Future()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    finally:
        cerrar_puerto_ignicion()
