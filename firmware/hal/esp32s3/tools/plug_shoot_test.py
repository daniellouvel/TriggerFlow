"""
TriggerFlow -- prises connectées en mode tir (carte V3, USB natif)

But : vérifier sur le matériel ce que le firmware 0.3.8 annonce sans l'avoir
testé : pendant la coupure du Wi-Fi du mode tir, une commande de prise est
gardée, puis envoyée au retour du Wi-Fi, avec des reprises chaque seconde
pendant 30 s le temps que la prise se reconnecte.

Programme envoyé (mode tir, sans limite de durée) :
    t = 0     prise éteinte   (partie avant la coupure du Wi-Fi)
    t = 6 s   prise allumée   (donnée PENDANT la coupure : doit être gardée)
    t = 8 s   fin de séquence (le Wi-Fi revient)

Le script suit toutes les 0,25 s, par USB (le Wi-Fi coupé ne le gêne pas) :
l'état de la séquence, le Wi-Fi (actif ou non), le nombre de clients, et les
compteurs d'acquittements/échecs de prise (GET_WIFI). Il affiche seulement les
changements, avec l'heure depuis le START.

Ce que le script ne voit PAS : l'état réel de la prise. Il faut regarder la
lampe (ou entendre le relais) et noter l'heure à laquelle elle s'allume.

ATTENTION : la prise commute ce qui y est branché. La laisser branchée sur une
lampe ou rien, pas sur une charge qui ne doit pas être coupée.

Usage :
  python plug_shoot_test.py --port COM16 --plug 192.168.4.50
  (éditeur PC fermé ; nécessite pyserial)
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload


def program(plug):
    return {
        "version": 1, "name": "t_plug_shoot",
        "nodes": [
            {"id": 1, "type": "START", "params": {"shoot_mode": "on", "shoot_max_min": 0}},
            {"id": 2, "type": "SMART_PLUG", "params": {"address": plug, "action": "off"}},
            {"id": 3, "type": "DELAY", "params": {"duration": 6000, "unit": "ms"}},
            {"id": 4, "type": "SMART_PLUG", "params": {"address": plug, "action": "on"}},
            {"id": 5, "type": "DELAY", "params": {"duration": 2000, "unit": "ms"}},
            {"id": 6, "type": "END", "params": {}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
            {"from": {"node": 4, "port": "out"}, "to": {"node": 5, "port": "in"}},
            {"from": {"node": 5, "port": "out"}, "to": {"node": 6, "port": "in"}},
        ],
    }


def snapshot(ser):
    w = cmd(ser, {"cmd": "GET_WIFI"})
    s = cmd(ser, {"cmd": "GET_STATUS"})
    return (s.get("state"), w.get("active"), w.get("clients"), w.get("plug_acks"), w.get("plug_failures"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--plug", required=True)
    ap.add_argument("--after", type=float, default=45.0, help="secondes de suivi après la fin")
    args = ap.parse_args()

    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(0.5)
        assert cmd(ser, {"cmd": "PING_PLUG", "address": args.plug}, timeout_s=15)["answered"], \
            "la prise ne répond pas avant le test"
        reply = upload(ser, program(args.plug))
        assert reply["ok"], reply
        before = snapshot(ser)
        print(f"Avant   : état={before[0]} wifi={before[1]} clients={before[2]} acks={before[3]} échecs={before[4]}")
        try:
            assert cmd(ser, {"cmd": "START"})["ok"]
            t0 = time.time()
            last = None
            ended = None
            while True:
                snap = snapshot(ser)
                now = time.time() - t0
                if snap != last:
                    print(f"{now:6.2f} s  état={snap[0]} wifi={snap[1]} clients={snap[2]} acks={snap[3]} échecs={snap[4]}")
                    last = snap
                if snap[0] == "IDLE" and ended is None:
                    ended = now
                if ended is not None and now - ended > args.after:
                    break
                time.sleep(0.25)
        finally:
            try:
                cmd(ser, {"cmd": "STOP"})
            except Exception:
                pass
        final = snapshot(ser)
        print(f"Après   : état={final[0]} wifi={final[1]} clients={final[2]} acks={final[3]} échecs={final[4]}")
        print(f"Acquittements de prise en plus : {(final[3] or 0) - (before[3] or 0)}; "
              f"échecs en plus : {(final[4] or 0) - (before[4] or 0)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
