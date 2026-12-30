"""
TriggerFlow -- banc « latence du premier front après PAUSE/RESUME » (E3, 2026-12-04).

Programme : START -> LOOP -> INPUT (Entrée 1, front montant) -> FLASH_TRIGGER
(Flash 1, 100 µs), le flash revenant à LOOP. Le flash est armé pour l'interruption
d'entrée : ~6 µs mesurés. PAUSE retire ce tir ; sans réarmement, le premier front
après RESUME passait par le moteur (25 à 38 µs).

Chaque cycle : PAUSE, RESUME, 0,2 s de silence, puis le générateur (COM17, GPIO4 ->
Entrée 1) envoie deux fronts à 100 ms d'écart (`TRAIN 100 100000 2 4`) :
  - front A : le premier après RESUME (tir réarmé par RESUME) ;
  - front B : le suivant (armé normalement) -- la référence du même cycle.
Les fronts pairs de la capture sont donc des A, les impairs des B.

Pendant la fenêtre : capture PulseView (D1 générateur, D2 flash), 100 M échantillons
à 4 MHz (25 s). Lancer la capture, PUIS ce script (--cycles 40 ~ 20 s).

Usage : python resume_bench.py --port COM16 --gen COM17 --cycles 40
(éditeur PC fermé ; nécessite pyserial)
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload

PROGRAM = {
    "version": 1, "name": "t_reprise",
    "nodes": [
        {"id": 1, "type": "START", "params": {"shoot_mode": "on", "shoot_max_min": 0}},
        {"id": 2, "type": "LOOP", "params": {"count": 1000000}},
        {"id": 3, "type": "INPUT", "params": {"channel": "Entrée 1", "edge": "rising"}},
        {"id": 4, "type": "FLASH_TRIGGER", "params": {"channel": "Flash 1", "duration": 100, "unit": "us"}},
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
    ap.add_argument("--gen", default="COM17")
    ap.add_argument("--cycles", type=int, default=40)
    args = ap.parse_args()

    gen = serial.Serial(args.gen, 115200, timeout=0.3)
    gen.write(b"STOP\r\n")
    time.sleep(0.3)
    gen.read(200)
    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(0.5)
        print(f"Firmware {cmd(ser, {'cmd': 'GET_INFO'}).get('firmware_version')}")
        assert upload(ser, PROGRAM)["ok"]
        assert cmd(ser, {"cmd": "START"})["ok"]
        time.sleep(1.0)
        try:
            for i in range(args.cycles):
                assert cmd(ser, {"cmd": "PAUSE"})["ok"]
                time.sleep(0.05)
                assert cmd(ser, {"cmd": "RESUME"})["ok"]
                time.sleep(0.2)
                gen.write(b"TRAIN 100 100000 2 4\r\n")
                time.sleep(0.3)
                gen.read(100)
            print(f"{args.cycles} cycles faits.")
        finally:
            try:
                cmd(ser, {"cmd": "STOP"})
                print("État final :", cmd(ser, {"cmd": "GET_STATUS"}))
            except Exception as exc:
                print(f"STOP/GET_STATUS : {exc}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
