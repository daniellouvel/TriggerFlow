"""
TriggerFlow -- banc « PAUSE/RESUME autour d'un tir armé » (E3 + E5, 2026-12-04).

Programme de base : celui de join_bench.py (variante barrier, mode tir) : START ->
LOOP -> INPUT (Entrée 1, front montant) -> DELAY en parallèle -> Flash 1 comme
jonction -> retour au LOOP. Le générateur (COM17, GPIO4 -> Entrée 1) fournit les
fronts d'entrée. Scénarios (--mode) :

  after    : PAUSE, RESUME, 0,2 s de silence, puis deux fronts à 100 ms
             (`TRAIN 100 100000 2 4`). Branches de 500 et 1000 µs. Front A = le
             premier après RESUME (jonction à réarmer), front B = le suivant.
             Les mesures paires de la capture sont des A, les impaires des B.
  pending  : un front arrive, PAUSE 30 ms plus tard alors que les branches (50, 100
             et, avec --branches 3, 75 ms) attendent encore ; RESUME 0,25 s après.
             Le flash doit partir 100 ms + durée de la pause après le front.
  sweep    : comme pending (branches de 50 et 100 ms, flash à 100 ms), mais la PAUSE
             est envoyée de 95 à 145 ms après la commande du front (pas de 2,5 ms), donc
             autour de la date du tir : avant, pendant, après le départ du flash.
             Attendu : un seul flash par front, à 100 ms (PAUSE trop tardive) ou à
             100 ms + durée de la pause (PAUSE assez tôt).
  inpause  : PAUSE, un front d'entrée pendant la pause, RESUME. Branches 500 et
             1000 µs. Attendu : aucun flash (« une entrée reçue pendant la pause est
             perdue », firmware/CLAUDE.md) et `lost.paused` qui augmente de 1.
  delay    : programme différent : INPUT -> DELAY 100 ms -> Flash 1 (un seul DELAY, tir
             armé sur l'alarme du minuteur, pas sur l'interruption d'entrée). Un
             front, PAUSE 30 ms plus tard, RESUME 0,25 s après : comme pending.

Pendant la fenêtre : capture PulseView (D1 générateur, D2 flash). Lancer le script,
puis la capture 2 s plus tard. Capture de 500 M d'échantillons à 24 MHz = 20,8 s :
rester sous cette durée (--cycles).

Usage : python join_resume_bench.py --mode pending --cycles 20
(éditeur PC fermé ; nécessite pyserial)
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload
from join_bench import program


def delay_program():
    """INPUT -> DELAY 100 ms -> FLASH_TRIGGER, mode tir : un seul DELAY, armé sur l'alarme."""
    return {
        "version": 1, "name": "t_delay_reprise",
        "nodes": [
            {"id": 1, "type": "START", "params": {"shoot_mode": "on", "shoot_max_min": 0}},
            {"id": 2, "type": "LOOP", "params": {"count": 1000000}},
            {"id": 3, "type": "INPUT", "params": {"channel": "Entrée 1", "edge": "rising"}},
            {"id": 4, "type": "DELAY", "params": {"duration": 100000, "unit": "us"}},
            {"id": 5, "type": "FLASH_TRIGGER", "params": {"channel": "Flash 1", "duration": 100, "unit": "us"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "continue"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
            {"from": {"node": 4, "port": "out"}, "to": {"node": 5, "port": "in"}},
            {"from": {"node": 5, "port": "out"}, "to": {"node": 2, "port": "in"}},
        ],
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--gen", default="COM17")
    ap.add_argument("--mode", choices=["after", "pending", "sweep", "inpause", "delay"], required=True)
    ap.add_argument("--cycles", type=int, default=30)
    ap.add_argument("--branches", type=int, choices=[2, 3], default=2, help="mode pending seulement")
    args = ap.parse_args()

    if args.mode == "delay":
        prog = delay_program()
    elif args.mode in ("pending", "sweep"):
        prog = program("barrier", True, args.branches, [50000, 100000, 75000, 25000])
    else:
        prog = program("barrier", True, 2, None)

    gen = serial.Serial(args.gen, 115200, timeout=0.3)
    gen.write(b"STOP\r\n")
    time.sleep(0.3)
    gen.read(200)
    pauses = []
    offsets = []
    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(0.5)
        print(f"Firmware {cmd(ser, {'cmd': 'GET_INFO'}).get('firmware_version')}")
        assert upload(ser, prog)["ok"]
        assert cmd(ser, {"cmd": "START"})["ok"]
        time.sleep(1.0)
        try:
            print(">>> lancer la capture PulseView maintenant si ce n'est pas fait <<<", flush=True)
            time.sleep(3.0)
            for i in range(args.cycles):
                if args.mode == "after":
                    assert cmd(ser, {"cmd": "PAUSE"})["ok"]
                    time.sleep(0.05)
                    assert cmd(ser, {"cmd": "RESUME"})["ok"]
                    time.sleep(0.2)
                    gen.write(b"TRAIN 100 100000 2 4\r\n")
                    time.sleep(0.3)
                elif args.mode == "inpause":
                    assert cmd(ser, {"cmd": "PAUSE"})["ok"]
                    time.sleep(0.05)
                    gen.write(b"PULSE 100 4\r\n")
                    time.sleep(0.2)
                    assert cmd(ser, {"cmd": "RESUME"})["ok"]
                    time.sleep(0.3)
                else:
                    # pending / delay : PAUSE 30 ms après le front ; sweep : de 90 à 110 ms
                    offset = 0.095 + 0.0025 * (i % 21) if args.mode == "sweep" else 0.030
                    offsets.append(offset)
                    gen.write(b"PULSE 100 4\r\n")
                    t_edge = time.perf_counter()
                    time.sleep(max(0.0, offset - (time.perf_counter() - t_edge)))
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
            if args.mode == "sweep":
                print("Décalages PAUSE (ms après le front, horloge PC) :", [round(o * 1e3) for o in offsets])
        finally:
            try:
                st = cmd(ser, {"cmd": "GET_STATUS"})
                print("État avant STOP :", st)
                cmd(ser, {"cmd": "STOP"})
                print("État final :", cmd(ser, {"cmd": "GET_STATUS"}))
            except Exception as exc:
                print(f"STOP/GET_STATUS : {exc}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
