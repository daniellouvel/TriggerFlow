"""
TriggerFlow -- essai des corrections du firmware 0.3.16 sur la carte.

Débranchez les électrovannes avant de lancer : la sortie Vanne 1 s'ouvre
pendant l'essai. La carte doit être alimentée en 12 V.

Vérifie, par USB :
  - LOOP refuse un nombre d'itérations hors de 0 à 65534 ;
  - une boucle sans vraie attente est arrêtée par la carte (défaut "loop"),
    la vanne est refermée, et la carte repart ensuite normalement. Le script
    affiche le temps pendant lequel la carte n'a pas répondu ;
  - une boucle avec un vrai délai tourne, va au bout, et STOP l'arrête ;
  - trop de branches en parallèle : séquence arrêtée (défaut "branches"),
    vanne refermée ;
  - tester une prise (PING_PLUG) est refusé pendant une séquence ; sans
    séquence, une adresse où rien ne répond donne "answered": false.
Le programme chargé sur la carte est remplacé.

Ne vérifie PAS : la latence (latency_bench.py et l'analyseur), une vraie
prise connectée, les messages affichés par l'éditeur.

Usage : python self_stop_test.py --port COM16 [--plug 192.168.4.250]
(éditeur PC fermé ; nécessite pyserial ; --plug = adresse où rien ne répond)
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload, wait_idle

VALVE = "Vanne 1"


def wire(source, port, target):
    return {"from": {"node": source, "port": port}, "to": {"node": target, "port": "in"}}


def node(node_id, block, **params):
    return {"id": node_id, "type": block, "params": params}


def loop_program(count, duration, unit):
    """Vanne ouverte, puis `count` attentes, puis fin."""
    return {"version": 1, "name": "t_boucle", "nodes": [
        node(1, "START"),
        node(2, "VALVE", channel=VALVE, state="on"),
        node(3, "LOOP", count=count),
        node(4, "DELAY", duration=duration, unit=unit),
        node(5, "END"),
    ], "connections": [wire(1, "out", 2), wire(2, "out", 3), wire(3, "continue", 4),
                       wire(4, "out", 3), wire(3, "done", 5)]}


def nested_program():
    """Deux boucles l'une dans l'autre, sans aucune attente."""
    return {"version": 1, "name": "t_imbrique", "nodes": [
        node(1, "START"),
        node(2, "VALVE", channel=VALVE, state="on"),
        node(3, "LOOP", count=65534),
        node(4, "LOOP", count=65534),
        node(5, "VARIABLE", mode="constant", value=1),
        node(6, "END"),
    ], "connections": [wire(1, "out", 2), wire(2, "out", 3), wire(3, "continue", 4),
                       wire(4, "continue", 5), wire(5, "out", 4), wire(4, "done", 3),
                       wire(3, "done", 6)]}


def branches_program():
    """Vanne ouverte, puis 20 attentes en parallèle (la carte en suit 16)."""
    nodes = [node(1, "START"), node(2, "VALVE", channel=VALVE, state="on")]
    connections = [wire(1, "out", 2)]
    next_id = 7
    for relay in range(3, 7):
        nodes.append(node(relay, "VARIABLE", mode="constant", value=1))
        connections.append(wire(2, "out", relay))
    # Quatre relais, chacun vers quatre blocs, dont un relais de plus.
    nodes.append(node(next_id, "VARIABLE", mode="constant", value=1))
    children = [next_id] + list(range(next_id + 1, next_id + 16))
    for i, child in enumerate(children):
        if i:
            nodes.append(node(child, "DELAY", duration=1, unit="s"))
        connections.append(wire(3 + i // 4, "out", child))
    for child in range(next_id + 16, next_id + 20):
        nodes.append(node(child, "DELAY", duration=1, unit="s"))
        connections.append(wire(next_id, "out", child))
    return {"version": 1, "name": "t_branches", "nodes": nodes, "connections": connections}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--plug", default="192.168.4.250")
    args = ap.parse_args()
    results = []

    def check(label, got, expected):
        ok = got == expected
        results.append(ok)
        print(f"{'OK    ' if ok else 'ÉCHEC '} {label} : {got} (attendu {expected})", flush=True)

    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(0.5)

        def status():
            return cmd(ser, {"cmd": "GET_STATUS"})

        def valve_open():
            return bool(cmd(ser, {"cmd": "GET_OUTPUTS"})["outputs"].get(VALVE))

        def load(program):
            reply = upload(ser, program)
            assert reply["ok"], reply

        def check_stopped(label, program, fault):
            load(program)
            t0 = time.time()
            cmd(ser, {"cmd": "START"}, timeout_s=10)
            state = cmd(ser, {"cmd": "GET_STATUS"}, timeout_s=10)
            busy_ms = (time.time() - t0) * 1000
            deadline = time.time() + 5
            while state["state"] == "RUNNING" and time.time() < deadline:
                time.sleep(0.05)
                state = status()
            check(f"{label}, état", (state["state"], state.get("fault")), ("ERROR", fault))
            check(f"{label}, vanne ouverte", valve_open(), False)
            print(f"       START puis GET_STATUS : réponses reçues en {busy_ms:.0f} ms")
            check(f"{label}, STOP accepté", cmd(ser, {"cmd": "STOP"})["ok"], True)
            load(loop_program(3, 10, "ms"))
            cmd(ser, {"cmd": "START"})
            wait_idle(ser)
            check(f"{label}, une séquence normale repart ensuite", status().get("fault"), None)

        version = cmd(ser, {"cmd": "GET_INFO"}).get("firmware_version", "0")
        print(f"Firmware {version}")
        if tuple(int(n) for n in version.split(".")) < (0, 3, 16):
            print("Il faut la version 0.3.16 ou plus : avant, cet essai bloquerait la carte.")
            return 1
        cmd(ser, {"cmd": "STOP"})
        try:
            for count, accepted in ((100000, False), (65535, False), (65534, True)):
                check(f"boucle de {count} acceptée", upload(ser, loop_program(count, 1, "ms"))["ok"], accepted)

            lost_before = status()["lost"]["queue"]
            check_stopped("boucles sans attente", nested_program(), "loop")
            check_stopped("boucle avec un délai nul", loop_program(65534, 0, "us"), "loop")
            check_stopped("20 branches en parallèle", branches_program(), "branches")

            check("fronts d'entrée annoncés perdus pendant ces arrêts", status()["lost"]["queue"] - lost_before, 0)

            load(loop_program(2000, 1, "ms"))
            t0 = time.time()
            cmd(ser, {"cmd": "START"})
            wait_idle(ser, timeout_s=10)
            check("2000 tours de 1 ms, défaut", status().get("fault"), None)
            check("2000 tours de 1 ms, durée d'environ 2 s", 1.9 < time.time() - t0 < 3, True)

            load(loop_program(65534, 10, "ms"))
            cmd(ser, {"cmd": "START"})
            time.sleep(1)
            check("boucle longue avec délai, état", status()["state"], "RUNNING")
            ping = {"cmd": "PING_PLUG", "address": args.plug}
            check("prise pendant une séquence, refusée", "sequence active" in cmd(ser, ping).get("error", ""), True)
            cmd(ser, {"cmd": "STOP"})
            check("boucle longue après STOP, état", status()["state"], "IDLE")

            t0 = time.time()
            reply = cmd(ser, ping, timeout_s=10)
            check("prise absente", (reply["ok"], reply.get("answered")), (True, False))
            print(f"       réponse en {(time.time() - t0) * 1000:.0f} ms")
            check("la carte répond ensuite, état", status()["state"], "IDLE")
        finally:
            cmd(ser, {"cmd": "STOP"}, timeout_s=10)
            cmd(ser, {"cmd": "SET_OUTPUT", "channel": VALVE, "state": "off"})
            print("Renvoyez votre programme depuis l'éditeur.")
    print(f"\n{sum(results)}/{len(results)} vérifications réussies")
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
