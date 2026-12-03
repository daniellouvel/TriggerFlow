"""
TriggerFlow -- relevé de la température de la puce (sonde interne de l'ESP32-S3)

But : savoir de combien la puce chauffe à 240 MHz, carte V3 dans son boîtier,
sans instrument externe. Le firmware (0.3.9 et suivants) renvoie la dernière
lecture de la sonde dans GET_STATUS ("chip_temp_c", relue chaque seconde). Ce
script interroge GET_STATUS toutes les `--every` secondes, écrit un fichier CSV
et affiche un résumé.

Ce que la mesure est, et n'est pas :
  - c'est la température du silicium, pas celle du boîtier ni de l'air ;
  - la sonde n'est pas étalonnée (quelques °C d'erreur possible) : l'écart entre
    deux scénarios est plus fiable que la valeur absolue ;
  - la consommation n'est PAS mesurée.

Scénarios (--scenario) :
  idle   carte au repos, Wi-Fi actif, aucun programme ne tourne ;
  run    séquence en boucle (DELAY puis impulsion), Wi-Fi actif ;
  shoot  même séquence, mode tir (Wi-Fi coupé, shoot_max_min = 0 : sans limite).

Les scénarios run et shoot déclenchent une impulsion toutes les 100 ms sur la
sortie --channel (Flash 1 par défaut) : débrancher tout flash ou toute charge
raccordée à cette sortie, ou en choisir une autre.

Usage :
  1. Fermer l'éditeur PC (un port COM n'a qu'un propriétaire).
  2. Laisser la carte revenir à la température de repos entre deux scénarios.
  3. python thermal_test.py --port COM16 --scenario idle --minutes 20 --room 21.5
     (nécessite pyserial : pip install pyserial)

--room : température de la pièce relevée à la main, notée dans le CSV.
Le script s'arrête sur Ctrl+C et envoie STOP dans tous les cas.
"""
import argparse
import csv
import statistics
import time
from datetime import datetime

import serial

from hardware_smoke_test import cmd, upload


def loop_program(channel, shoot):
    start_params = {"shoot_mode": "on", "shoot_max_min": 0} if shoot else {}
    return {
        "version": 1, "name": "t_thermal",
        "nodes": [
            {"id": 1, "type": "START", "params": start_params},
            {"id": 2, "type": "LOOP", "params": {"count": 1000000}},
            {"id": 3, "type": "DELAY", "params": {"duration": 100, "unit": "ms"}},
            {"id": 4, "type": "PULSE_OUTPUT", "params": {"channel": channel, "duration": 100, "unit": "us"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "continue"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
            {"from": {"node": 4, "port": "out"}, "to": {"node": 2, "port": "in"}},
        ],
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--scenario", choices=["idle", "run", "shoot"], required=True)
    ap.add_argument("--minutes", type=float, default=20.0)
    ap.add_argument("--every", type=float, default=5.0, help="secondes entre deux relevés")
    ap.add_argument("--channel", default="Flash 1")
    ap.add_argument("--room", type=float, default=None, help="température de la pièce (°C)")
    ap.add_argument("--out", default=None, help="fichier CSV (par défaut thermal_<scénario>_<date>.csv)")
    args = ap.parse_args()

    out = args.out or f"thermal_{args.scenario}_{datetime.now():%Y%m%d_%H%M%S}.csv"
    rows = []
    print(f"Ouverture de {args.port}...")
    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(1.0)
        info = cmd(ser, {"cmd": "GET_INFO"})
        print(f"Firmware : {info.get('firmware_version', info)}")
        first = cmd(ser, {"cmd": "GET_STATUS"})
        if "chip_temp_c" not in first:
            print("GET_STATUS ne renvoie pas chip_temp_c : firmware sans la sonde (avant 0.3.9) "
                  "ou première lecture pas encore faite. Abandon.")
            return 1
        try:
            if args.scenario != "idle":
                reply = upload(ser, loop_program(args.channel, args.scenario == "shoot"))
                assert reply["ok"], reply
                assert cmd(ser, {"cmd": "START"})["ok"]
            t0 = time.time()
            end = t0 + args.minutes * 60
            while time.time() < end:
                status = cmd(ser, {"cmd": "GET_STATUS"})
                temp = status.get("chip_temp_c")
                rows.append((round(time.time() - t0, 1), temp, status.get("state")))
                print(f"{rows[-1][0]:8.1f} s  {temp} °C  {status.get('state')}")
                time.sleep(args.every)
        except KeyboardInterrupt:
            print("Interrompu.")
        finally:
            try:
                cmd(ser, {"cmd": "STOP"})
            except Exception:
                pass

    with open(out, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["scenario", args.scenario, "room_c", args.room])
        w.writerow(["t_s", "chip_temp_c", "state"])
        w.writerows(rows)

    temps = [r[1] for r in rows if r[1] is not None]
    if temps:
        print(f"\nScénario {args.scenario} : {len(temps)} relevés sur {rows[-1][0]:.0f} s")
        print(f"  début {temps[0]:.1f} °C, fin {temps[-1]:.1f} °C, "
              f"min {min(temps):.1f}, max {max(temps):.1f}, médiane {statistics.median(temps):.1f}")
        print(f"  montée sur la durée : {temps[-1] - temps[0]:+.1f} °C")
    print(f"Fichier : {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
