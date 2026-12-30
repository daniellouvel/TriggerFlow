"""
TriggerFlow -- côté carte V3 du banc de latence entrée -> flash (docs/09 §9.4.1)

Charge le programme de mesure, le démarre, puis NE FAIT PLUS RIEN sur le port
USB pendant la capture : la mesure du 3/12/2026 a été faite « USB natif branché,
au repos », et des commandes pendant la capture changeraient ce qu'on mesure.

Programme : START -> LOOP -> INPUT (Entrée 1, front montant) -> FLASH_TRIGGER
(Flash 1, 100 µs) -> retour au LOOP.

  --shoot off   mode tir désactivé (Wi-Fi actif)         [référence]
  --shoot on    mode tir : le Wi-Fi est coupé 0,5 à 3 s après le START, sans limite
                de durée. Lancer la capture APRÈS ce délai (le script le dit).

Déroulé :
  1. le script charge et démarre le programme ;
  2. (mode tir) il attend 5 s puis vérifie par GET_WIFI que le Wi-Fi est coupé ;
  3. il se tait pendant --hold secondes : c'est la fenêtre de capture ;
  4. il envoie STOP et affiche l'état final.

Pendant l'étape 3 : lancer la capture PulseView, puis `TRAIN 100 10000 1000 4` sur la
console du générateur, arrêter la capture, enregistrer le .sr.

Usage : python latency_bench.py --port COM16 --shoot on --hold 120
(éditeur PC fermé ; nécessite pyserial)
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload


def program(shoot):
    start_params = {"shoot_mode": "on", "shoot_max_min": 0} if shoot else {}
    return {
        "version": 1, "name": "t_latence_" + ("tir" if shoot else "wifi"),
        "nodes": [
            {"id": 1, "type": "START", "params": start_params},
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
