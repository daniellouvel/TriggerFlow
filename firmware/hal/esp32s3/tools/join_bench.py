"""
TriggerFlow -- banc « sortie après une jonction » (E5, 2026-12-04).

Programme : START -> LOOP -> INPUT (Entrée 1, front montant) -> deux DELAY en
parallèle (500 µs et 1000 µs) qui se rejoignent sur FLASH_TRIGGER (Flash 1,
100 µs, la jonction est le flash lui-même) -> retour à LOOP. Le flash part à
1000 µs + la surcharge du chemin : par le moteur (~38 µs mesurés après une
convergence) ou, jonction repliée, par l'interruption (~6 µs attendus).

Mesure à l'analyseur : front montant du générateur (D1) -> début de
l'impulsion du flash (D2, actif bas, front descendant), moins 1000 µs.

Pendant la fenêtre : capture PulseView (D1 générateur, D2 flash), 100 M
échantillons à 4 MHz ; puis `TRAIN 100 20000 1000 4` sur COM17 (un front toutes
les 20 ms). Le port USB reste silencieux pendant la capture.

Usage : python join_bench.py --port COM16 --gen COM17 --hold 25
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload

PROGRAM = {
    "version": 1, "name": "t_jonction",
    "nodes": [
        {"id": 1, "type": "START", "params": {"shoot_mode": "on", "shoot_max_min": 0}},
        {"id": 2, "type": "LOOP", "params": {"count": 1000000}},
        {"id": 3, "type": "INPUT", "params": {"channel": "Entrée 1", "edge": "rising"}},
        {"id": 4, "type": "DELAY", "params": {"duration": 500, "unit": "us"}},
        {"id": 5, "type": "DELAY", "params": {"duration": 1000, "unit": "us"}},
        {"id": 6, "type": "FLASH_TRIGGER", "params": {"channel": "Flash 1", "duration": 100, "unit": "us"}},
    ],
    "connections": [
        {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
        {"from": {"node": 2, "port": "continue"}, "to": {"node": 3, "port": "in"}},
        {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
        {"from": {"node": 3, "port": "out"}, "to": {"node": 5, "port": "in"}},
        {"from": {"node": 4, "port": "out"}, "to": {"node": 6, "port": "in"}},
        {"from": {"node": 5, "port": "out"}, "to": {"node": 6, "port": "in"}},
        {"from": {"node": 6, "port": "out"}, "to": {"node": 2, "port": "in"}},
    ],
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--gen", default="COM17")
    ap.add_argument("--hold", type=float, default=25.0)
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
            print(">>> lancer la capture PulseView maintenant si ce n'est pas fait, puis le train <<<", flush=True)
            time.sleep(2.0)
            gen.write(b"TRAIN 100 20000 1000 4\r\n")
            time.sleep(args.hold)
            gen.read(100)
        finally:
            try:
                cmd(ser, {"cmd": "STOP"})
                print("État final :", cmd(ser, {"cmd": "GET_STATUS"}))
            except Exception as exc:
                print(f"STOP/GET_STATUS : {exc}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
