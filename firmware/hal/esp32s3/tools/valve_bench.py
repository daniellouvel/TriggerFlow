"""
TriggerFlow -- côté carte V3 du banc « retard d'une fois par seconde sur la vanne »
(docs/09 §9.4.1, mesures complémentaires du 3/12/2026).

Même principe que latency_bench.py : charge le programme, le démarre, puis NE FAIT
PLUS RIEN sur le port USB pendant la capture (des commandes changeraient ce qu'on
mesure).

Programme : START -> LOOP -> INPUT (Entrée 1, front montant) -> MERGE, qui lance
VALVE Vanne 1 (impulsion 5 ms) et FLASH_TRIGGER Flash 1 (100 µs) par la tâche
moteur (la Convergence empêche le tir depuis l'interruption). Le flash est câblé
en sortie 0 de la Convergence, la vanne en sortie 1 : la vanne passe d'abord, comme
dans les mesures du 3/12.

  --shoot on|off   mode tir (Wi-Fi coupé) ou non. Les mesures du retard ont été
                   faites en mode tir.

Pendant la fenêtre : lancer la capture PulseView (D1 générateur, D2 flash, D3 drain
de la vanne), puis `TRAIN 100 20000 1000 4` sur la console du générateur (un front
toutes les 20 ms, 20 s), arrêter la capture, enregistrer le .sr.

À comparer entre firmwares : mêmes branchements, même programme, même mode.
Regarder, pour chaque front, le délai entrée -> ouverture de la vanne : le retard
cherché est d'environ +11 µs (36 µs au lieu de 25 µs) une fois par seconde.

Usage : python valve_bench.py --port COM16 --shoot on --hold 120
(éditeur PC fermé ; nécessite pyserial)
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload


def program(shoot):
    start_params = {"shoot_mode": "on", "shoot_max_min": 0} if shoot else {}
    return {
        "version": 1, "name": "t_vanne_" + ("tir" if shoot else "wifi"),
        "nodes": [
            {"id": 1, "type": "START", "params": start_params},
            {"id": 2, "type": "LOOP", "params": {"count": 1000000}},
            {"id": 3, "type": "INPUT", "params": {"channel": "Entrée 1", "edge": "rising"}},
            {"id": 4, "type": "MERGE", "params": {}},
            {"id": 5, "type": "FLASH_TRIGGER", "params": {"channel": "Flash 1", "duration": 100, "unit": "us"}},
            {"id": 6, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "pulse", "duration": 5, "unit": "ms"}},
            {"id": 7, "type": "END", "params": {}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "continue"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
            # Flash en premier câblé = sortie 0 ; la vanne = branche supplémentaire,
            # exécutée avant (scheduler_advance, EXEC_CONTINUE).
            {"from": {"node": 4, "port": "out"}, "to": {"node": 5, "port": "in"}},
            {"from": {"node": 4, "port": "out"}, "to": {"node": 6, "port": "in"}},
            {"from": {"node": 5, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 6, "port": "out"}, "to": {"node": 7, "port": "in"}},
        ],
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--shoot", choices=["on", "off"], required=True)
    ap.add_argument("--hold", type=float, default=120.0, help="secondes de silence (fenêtre de capture)")
    args = ap.parse_args()
    shoot = args.shoot == "on"

    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(0.5)
        info = cmd(ser, {"cmd": "GET_INFO"})
        print(f"Firmware {info.get('firmware_version')}")
        reply = upload(ser, program(shoot))
        assert reply["ok"], reply
        assert cmd(ser, {"cmd": "START"})["ok"]
        try:
            if shoot:
                time.sleep(5.0)
                wifi = cmd(ser, {"cmd": "GET_WIFI"})
                assert wifi.get("active") is False, f"Wi-Fi encore actif : {wifi}"
                print("Mode tir : Wi-Fi coupé, séquence en cours.")
            else:
                time.sleep(1.0)
                wifi = cmd(ser, {"cmd": "GET_WIFI"})
                print(f"Mode tir désactivé : Wi-Fi actif={wifi.get('active')}, clients={wifi.get('clients')}.")
            print(f">>> FENÊTRE DE CAPTURE OUVERTE ({args.hold:.0f} s) : le port USB reste silencieux. <<<", flush=True)
            time.sleep(args.hold)
        finally:
            print("Fin de la fenêtre : STOP.")
            status = None
            try:
                cmd(ser, {"cmd": "STOP"})
                status = cmd(ser, {"cmd": "GET_STATUS"})
            except Exception as exc:
                print(f"STOP/GET_STATUS : {exc}")
            print(f"État final : {status}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
