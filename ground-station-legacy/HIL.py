#!/usr/bin/env python3
"""
hil_transmitter.py  ─  HIL Transmitter para Laika Aerospace / Pegassi
=====================================================================
Lee GOLO32.TXT, limpia la ventana de anomalía (caída en rampa),
extrae solo las variables del F405 y las envía por USB/Serial al
STM32F405 a la frecuencia de muestreo original (~22 Hz).

Trama transmitida (CSV, terminada en \n):
    realTime_ms,q0,q1,q2,q3,axg,alt_m

Ejemplo:
    python hil_transmitter.py --port COM3 --file GOLO32.TXT
    python hil_transmitter.py --port /dev/ttyACM0 --file GOLO32.TXT --baud 115200
"""

import argparse
import csv
import sys
import time

import serial  # pip install pyserial


# ──────────────────────────────────────────────────────────────────
#  PARÁMETROS DE LIMPIEZA  (ajustar si se usa otro dataset)
# ──────────────────────────────────────────────────────────────────
T_CLEAN_START_MS   = 105_000
T_REAL_LIFTOFF_MS  = 1_634_313
AXG_REST = 0.0
ALT_REST = 0.0   # se calcula automáticamente

COL_TIME  = 'realTime'
COL_Q0    = 'q0'
COL_Q1    = 'q1'
COL_Q2    = 'q2'
COL_Q3    = 'q3'
COL_AXG   = 'axg'
COL_ALT   = 'altitudRelativa'


def load_and_clean(filepath: str) -> list[dict]:
    rows = []
    with open(filepath, newline='', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for row in reader:
            rows.append({
                'realTime': int(row[COL_TIME].strip()),
                'q0':  float(row[COL_Q0].strip()),
                'q1':  float(row[COL_Q1].strip()),
                'q2':  float(row[COL_Q2].strip()),
                'q3':  float(row[COL_Q3].strip()),
                'axg': float(row[COL_AXG].strip()),
                'alt': float(row[COL_ALT].strip()),
            })

    if not rows:
        raise ValueError("El dataset está vacío.")

    quiet_alts = [r['alt'] for r in rows if r['realTime'] < T_CLEAN_START_MS]
    alt_rest   = sum(quiet_alts) / len(quiet_alts) if quiet_alts else 0.0
    print(f"[INFO] Altitud de reposo calculada: {alt_rest:.4f} m")

    last_good_q = {'q0': 1.0, 'q1': 0.0, 'q2': 0.0, 'q3': 0.0}
    for r in rows:
        if r['realTime'] < T_CLEAN_START_MS:
            last_good_q = {k: r[k] for k in ('q0','q1','q2','q3')}

    print(f"[INFO] Último cuaternión de reposo: "
          f"q0={last_good_q['q0']:.4f}  q1={last_good_q['q1']:.4f}  "
          f"q2={last_good_q['q2']:.4f}  q3={last_good_q['q3']:.4f}")

    cleaned = []
    zeroed_count = 0
    for r in rows:
        t = r['realTime']
        if T_CLEAN_START_MS <= t < T_REAL_LIFTOFF_MS:
            cleaned.append({
                'realTime': t,
                'q0':  last_good_q['q0'],
                'q1':  last_good_q['q1'],
                'q2':  last_good_q['q2'],
                'q3':  last_good_q['q3'],
                'axg': AXG_REST,
                'alt': alt_rest,
            })
            zeroed_count += 1
        else:
            cleaned.append(r)

    print(f"[INFO] Filas en ventana de anomalía (limpiadas): {zeroed_count}")
    print(f"[INFO] Filas antes de la anomalía (datos reales): "
          f"{sum(1 for r in cleaned if r['realTime'] < T_CLEAN_START_MS)}")
    print(f"[INFO] Filas de vuelo real: "
          f"{sum(1 for r in cleaned if r['realTime'] >= T_REAL_LIFTOFF_MS)}")
    print(f"[INFO] Total filas a transmitir: {len(cleaned)}")

    return cleaned


def run_transmission(port: str, baud: int, rows: list[dict],
                     start_from_flight: bool, dry_run: bool) -> None:
    if start_from_flight:
        skip_until = T_REAL_LIFTOFF_MS - 5_000
        rows = [r for r in rows if r['realTime'] >= skip_until]
        print(f"[INFO] Modo --start-from-flight: comenzando en "
              f"t={rows[0]['realTime']} ms ({rows[0]['realTime']/1000:.1f} s)")

    ser = None
    if not dry_run:
        ser = serial.Serial(port, baud, timeout=1)
        print(f"[INFO] Puerto {port} abierto. Esperando HIL_READY del F405...")

        # Handshake: esperar la señal del micro (timeout 30 s)
        t_start = time.time()
        while True:
            if time.time() - t_start > 30:
                print("[ERROR] Timeout esperando HIL_READY. "
                      "¿Está flasheado con SIM_MODE activo?")
                ser.close()
                return
            line = ser.readline().decode('ascii', errors='ignore').strip()
            if line:
                print(f"  MCU: {line}")
            if line == "HIL_READY":
                print("[INFO] Handshake OK. Iniciando transmisión...")
                break
    else:
        print(f"[DRY-RUN] Sin puerto serie. Solo mostrando primeras 10 tramas.")

    prev_t = rows[0]['realTime']
    sent   = 0

    try:
        for i, r in enumerate(rows):
            dt_ms = r['realTime'] - prev_t
            prev_t = r['realTime']

            line = (
                f"{r['realTime']},"
                f"{r['q0']:.6f},"
                f"{r['q1']:.6f},"
                f"{r['q2']:.6f},"
                f"{r['q3']:.6f},"
                f"{r['axg']:.4f},"
                f"{r['alt']:.4f}\n"
            )

            if dry_run:
                if i < 10:
                    print(f"  [{i:>5}] {line}", end='')
                elif i == 10:
                    print("  ... (truncado)")
            else:
                if dt_ms > 0:
                    time.sleep(dt_ms / 1000.0)
                ser.write(line.encode('ascii'))
                sent += 1

                if sent % 100 == 0:
                    pct = 100.0 * i / len(rows)
                    t_s = r['realTime'] / 1000.0
                    print(f"  Enviados: {sent:>6}  t={t_s:>8.1f} s  "
                          f"axg={r['axg']:>6.3f} G  alt={r['alt']:>7.2f} m  "
                          f"({pct:.1f}%)")

    except KeyboardInterrupt:
        print("\n[INFO] Transmisión interrumpida por el usuario.")
    finally:
        if ser and ser.is_open:
            ser.close()
            print(f"[INFO] Puerto cerrado. Total enviados: {sent}")


def main():
    parser = argparse.ArgumentParser(
        description='HIL Transmitter – Laika Aerospace / Pegassi')
    parser.add_argument('--file',  default='D:\GOLO\GOLO32.TXT',
                        help='Ruta al dataset (default: GOLO32.TXT)')
    parser.add_argument('--port',  default='COM9',
                        help='Puerto serie del F405 (ej. COM3, /dev/ttyACM0)')
    parser.add_argument('--baud',  type=int, default=115200,
                        help='Velocidad de comunicación (default: 115200)')
    parser.add_argument('--start-from-flight', action='store_true',
                        help='Saltar el período de espera; empezar 5 s antes '
                             'del liftoff real')
    parser.add_argument('--dry-run', action='store_true',
                        help='No abrir puerto serie; mostrar las primeras '
                             '10 tramas y salir')
    args = parser.parse_args()

    print("=" * 60)
    print("  HIL Transmitter  ·  Laika Aerospace  ·  Pegassi")
    print("=" * 60)
    print(f"  Dataset      : {args.file}")
    print(f"  Puerto       : {args.port}  @{args.baud} bps")
    print(f"  Ventana limpia: {T_CLEAN_START_MS/1000:.0f} s → "
          f"{T_REAL_LIFTOFF_MS/1000:.1f} s")
    print("=" * 60)

    rows = load_and_clean(args.file)

    print()
    print("[INFO] Iniciando transmisión. Ctrl+C para detener.")
    print()

    run_transmission(
        port=args.port,
        baud=args.baud,
        rows=rows,
        start_from_flight=args.start_from_flight,
        dry_run=args.dry_run,
    )


if __name__ == '__main__':
    main()