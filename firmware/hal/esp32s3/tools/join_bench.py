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

Variantes (--variant) : barrier (ci-dessus, à lire sur D2, moins 1000 µs), merge
(Convergence puis flash, la première branche gagne : D2 moins 500 µs), valve
(la jonction est Vanne 1 en impulsion de 5 ms : front descendant de D3, moins
1000 µs). --shoot off garde le Wi-Fi actif.

Usage : python join_bench.py --port COM16 --gen COM17 --hold 25 --variant merge
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload

# Délais des branches (µs) : la jonction barrière part à la date de la plus longue (1000 µs).
# Les deux premiers sont ceux du banc d'origine ; --branches 3 ou 4 ajoute 750 puis 250 µs.
BRANCH_DELAYS = [500, 1000, 750, 250]


def program(variant, shoot, branches=2, delays=None):
    """variant : barrier (jonction = flash), merge (Convergence puis flash),
    valve (jonction = Vanne 1 en impulsion de 5 ms, à lire sur D3).
    branches : 2 (défaut) à 4 ; au-delà de 2, variantes barrier et merge seulement (merge : date de la branche la plus courte).
    delays : délais des branches en µs, à la place de BRANCH_DELAYS (join_resume_bench.py)."""
    BRANCH = delays if delays is not None else BRANCH_DELAYS
    assert 2 <= branches <= len(BRANCH)
    assert branches == 2 or variant in ("barrier", "merge")
    start = {"shoot_mode": "on", "shoot_max_min": 0} if shoot else {}
    out = {"valve": {"id": 6, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "pulse", "duration": 5, "unit": "ms"}}}.get(
        variant, {"id": 6, "type": "FLASH_TRIGGER", "params": {"channel": "Flash 1", "duration": 100, "unit": "us"}})
    nodes = [
        {"id": 1, "type": "START", "params": start},
        {"id": 2, "type": "LOOP", "params": {"count": 1000000}},
        {"id": 3, "type": "INPUT", "params": {"channel": "Entrée 1", "edge": "rising"}},
        {"id": 4, "type": "DELAY", "params": {"duration": BRANCH[0], "unit": "us"}},
        {"id": 5, "type": "DELAY", "params": {"duration": BRANCH[1], "unit": "us"}},
        out,
    ]
    conns = [
        {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
        {"from": {"node": 2, "port": "continue"}, "to": {"node": 3, "port": "in"}},
        {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
        {"from": {"node": 3, "port": "out"}, "to": {"node": 5, "port": "in"}},
    ]
    join = 6
    if variant == "merge":
        nodes.append({"id": 7, "type": "MERGE", "params": {}})
        join = 7
        conns.append({"from": {"node": 7, "port": "out"}, "to": {"node": 6, "port": "in"}})
    conns += [
        {"from": {"node": 4, "port": "out"}, "to": {"node": join, "port": "in"}},
        {"from": {"node": 5, "port": "out"}, "to": {"node": join, "port": "in"}},
        {"from": {"node": 6, "port": "out"}, "to": {"node": 2, "port": "in"}},
    ]
    for extra in range(2, branches):  # branches 3 et 4 : nœuds 8 et 9
        node_id = 6 + extra
        nodes.append({"id": node_id, "type": "DELAY", "params": {"duration": BRANCH[extra], "unit": "us"}})
        conns.append({"from": {"node": 3, "port": "out"}, "to": {"node": node_id, "port": "in"}})
        conns.append({"from": {"node": node_id, "port": "out"}, "to": {"node": join, "port": "in"}})
    name = "t_jonction_" + variant + ("" if branches == 2 else f"_{branches}br")
    return {"version": 1, "name": name, "nodes": nodes, "connections": conns}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--gen", default="COM17")
    ap.add_argument("--hold", type=float, default=25.0)
    ap.add_argument("--variant", choices=["barrier", "merge", "valve"], default="barrier")
    ap.add_argument("--shoot", choices=["on", "off"], default="on", help="off : Wi-Fi actif")
    ap.add_argument("--branches", type=int, choices=[2, 3, 4], default=2,
                    help="nombre de branches DELAY qui se rejoignent (variantes barrier et merge au-delà de 2)")
    args = ap.parse_args()

    gen = serial.Serial(args.gen, 115200, timeout=0.3)
    gen.write(b"STOP\r\n")
    time.sleep(0.3)
    gen.read(200)
    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(0.5)
        print(f"Firmware {cmd(ser, {'cmd': 'GET_INFO'}).get('firmware_version')}")
        assert upload(ser, program(args.variant, args.shoot == "on", args.branches))["ok"]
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
