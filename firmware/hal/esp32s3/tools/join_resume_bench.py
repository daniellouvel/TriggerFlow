"""
TriggerFlow -- banc « jonction repliée et PAUSE/RESUME » (E5 + E3, 2026-12-04).

Programme : celui de join_bench.py (variante barrier, mode tir) : START -> LOOP ->
INPUT (Entrée 1, front montant) -> deux DELAY en parallèle -> Flash 1 comme
jonction -> retour au LOOP. Deux scénarios (--mode) :

  after  : PAUSE, RESUME, 0,2 s de silence, puis le générateur (COM17, GPIO4 ->
           Entrée 1) envoie deux fronts à 100 ms (`TRAIN 100 100000 2 4`). Branches
           de 500 et 1000 µs, jonction à 1000 µs. Front A = le premier après RESUME
           (jonction à réarmer), front B = le suivant (référence du même cycle).
           Les mesures paires de la capture sont des A, les impaires des B.
           Attendu si RESUME réarme la jonction : A comme B, environ +9,5 µs.

  pending: un front arrive, puis PAUSE 30 ms plus tard, alors que les deux branches
           (50 et 100 ms) attendent encore ; RESUME 0,25 s après. Le temps restant est
           préservé : le flash doit partir environ 70 ms après RESUME, soit
           100 ms + durée de la pause après le front. La durée de la pause est lue sur
           l'horloge du PC (précision de l'ordre de la milliseconde au mieux) : la
           mesure ne vérifie donc que « un seul flash par front, à la bonne date à
           quelques ms près », pas la précision du délai restant.

Pendant la fenêtre : capture PulseView (D1 générateur, D2 flash) ; lancer la
capture, PUIS ce script. Durée : environ 0,6 s par cycle (after), 0,7 s (pending).
Capture de 500 M d'échantillons à 24 MHz = 20,8 s : --cycles 30 au plus.

Usage : python join_resume_bench.py --mode after --cycles 30
(éditeur PC fermé ; nécessite pyserial)
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload
from join_bench import program


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--gen", default="COM17")
    ap.add_argument("--mode", choices=["after", "pending"], required=True)
    ap.add_argument("--cycles", type=int, default=30)
    args = ap.parse_args()

    delays = [50000, 100000] if args.mode == "pending" else None
    gen = serial.Serial(args.gen, 115200, timeout=0.3)
    gen.write(b"STOP\r\n")
    time.sleep(0.3)
    gen.read(200)
    pauses = []
    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(0.5)
        print(f"Firmware {cmd(ser, {'cmd': 'GET_INFO'}).get('firmware_version')}")
        assert upload(ser, program("barrier", True, 2, delays))["ok"]
        assert cmd(ser, {"cmd": "START"})["ok"]
        time.sleep(1.0)
        try:
            print(">>> lancer la capture PulseView maintenant si ce n'est pas fait <<<", flush=True)
            time.sleep(3.0)
            for _ in range(args.cycles):
                if args.mode == "after":
                    assert cmd(ser, {"cmd": "PAUSE"})["ok"]
                    time.sleep(0.05)
                    assert cmd(ser, {"cmd": "RESUME"})["ok"]
                    time.sleep(0.2)
                    gen.write(b"TRAIN 100 100000 2 4\r\n")
                    time.sleep(0.3)
                else:
                    gen.write(b"PULSE 100 4\r\n")
                    time.sleep(0.03)
                    t0 = time.perf_counter()
                    assert cmd(ser, {"cmd": "PAUSE"})["ok"]
                    time.sleep(0.25)
                    assert cmd(ser, {"cmd": "RESUME"})["ok"]
                    pauses.append(time.perf_counter() - t0)
                    time.sleep(0.4)
                gen.read(100)
            print(f"{args.cycles} cycles faits.")
            if pauses:
                print("Durée PAUSE -> RESUME (horloge PC) : min %.1f ms, max %.1f ms, moyenne %.1f ms" % (
                    min(pauses) * 1e3, max(pauses) * 1e3, sum(pauses) / len(pauses) * 1e3))
        finally:
            try:
                cmd(ser, {"cmd": "STOP"})
                print("État final :", cmd(ser, {"cmd": "GET_STATUS"}))
            except Exception as exc:
                print(f"STOP/GET_STATUS : {exc}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
