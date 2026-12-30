"""
TriggerFlow -- essai de la limite de vannes ouvertes ensemble (firmware 0.3.15).

Débranchez les électrovannes avant de lancer : le premier essai ouvre les six
sorties à la fois, sans limite. La carte doit être alimentée en 12 V.

Le script envoie de petits programmes, puis lit le niveau réel des six sorties
(GET_OUTPUTS) et le nombre d'ouvertures refusées (GET_STATUS) :
  - vannes ouvertes par la tâche moteur (juste après START) ;
  - vannes ouvertes par l'interruption (après un DELAY), en marche et en impulsion ;
  - impulsions qui se suivent sans pause : aucune ne doit être refusée ;
  - commande manuelle (SET_OUTPUT).
Le programme chargé sur la carte est remplacé. La limite réglée avant l'essai
est remise à la fin.

Ne vérifie PAS : la latence (latency_bench.py et l'analyseur), le courant tiré,
la limite gardée après une coupure de courant (à regarder sur la page web).

Usage : python valve_limit_test.py --port COM16
(éditeur PC fermé ; nécessite pyserial)
"""
import argparse
import time

import serial

from hardware_smoke_test import cmd, upload

VALVES = [f"Vanne {i}" for i in range(1, 7)]


def program(name, blocks):
    """Un programme où les blocs (type, réglages) se suivent après START."""
    nodes = [{"id": 1, "type": "START", "params": {}}]
    nodes += [{"id": i, "type": t, "params": p} for i, (t, p) in enumerate(blocks, start=2)]
    connections = [{"from": {"node": i, "port": "out"}, "to": {"node": i + 1, "port": "in"}}
                   for i in range(1, len(nodes))]
    return {"version": 1, "name": name, "nodes": nodes, "connections": connections}


def valve(channel, **params):
    return ("VALVE", {"channel": channel, **params})


def delay(ms):
    return ("DELAY", {"duration": ms, "unit": "ms"})


def set_limit(ser, limit):
    reply = cmd(ser, {"cmd": "SET_VALVE_LIMIT", "max": limit})
    assert reply["ok"], reply


def open_valves(ser):
    outputs = cmd(ser, {"cmd": "GET_OUTPUTS"})["outputs"]
    return sum(1 for v in VALVES if outputs.get(v))


def refused(ser):
    return cmd(ser, {"cmd": "GET_STATUS"})["valves_refused"]


def run(ser, prog, wait_s):
    reply = upload(ser, prog)
    assert reply["ok"], reply
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(wait_s)


def check(results, label, got, expected):
    ok = got == expected
    results.append(ok)
    print(f"{'OK    ' if ok else 'ÉCHEC '} {label} : {got} (attendu {expected})")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    args = ap.parse_args()

    held = [valve(v, state="on") for v in VALVES]
    pulses = [valve(v, state="pulse", duration=1500, unit="ms") for v in VALVES]
    results = []
    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(0.5)
        print(f"Firmware {cmd(ser, {'cmd': 'GET_INFO'}).get('firmware_version')}")
        before = cmd(ser, {"cmd": "GET_STATUS"}).get("valve_limit")
        if before is None:
            print("Ce firmware n'a pas la limite de vannes : il faut la version 0.3.15 ou plus.")
            return 1
        cmd(ser, {"cmd": "STOP"})
        try:
            for limit in (0, 1, 4):
                set_limit(ser, limit)
                expected = limit or 6
                name = f"limite {limit}" if limit else "sans limite"
                for label, prog, wait_s in (
                    ("moteur, marche", program("t_moteur", held), 0.3),
                    ("interruption, marche", program("t_isr", [delay(100)] + held), 0.5),
                    ("interruption, impulsion", program("t_isr_imp", [delay(100)] + pulses), 0.5),
                ):
                    run(ser, prog, wait_s)
                    check(results, f"{name}, {label}, vannes ouvertes", open_valves(ser), expected)
                    check(results, f"{name}, {label}, refus", refused(ser), 6 - expected)
                    cmd(ser, {"cmd": "STOP"})
                    check(results, f"{name}, {label}, ouvertes après STOP", open_valves(ser), 0)

            set_limit(ser, 1)
            chain = []
            for v in VALVES:
                chain += [delay(100), valve(v, state="pulse", duration=100, unit="ms")]
            run(ser, program("t_relais", chain), 1.2)
            check(results, "limite 1, six impulsions qui se suivent, refus", refused(ser), 0)
            cmd(ser, {"cmd": "STOP"})

            set_limit(ser, 2)
            replies = [cmd(ser, {"cmd": "SET_OUTPUT", "channel": v, "state": "on"})["ok"] for v in VALVES[:3]]
            check(results, "limite 2, trois ouvertures à la main", replies, [True, True, False])
            check(results, "limite 2, à la main, vannes ouvertes", open_valves(ser), 2)
        finally:
            for v in VALVES:
                cmd(ser, {"cmd": "SET_OUTPUT", "channel": v, "state": "off"})
            cmd(ser, {"cmd": "STOP"})
            set_limit(ser, before)
            print(f"Limite remise à {before} (0 = sans limite). Renvoyez votre programme depuis l'éditeur.")
    print(f"\n{sum(results)}/{len(results)} vérifications réussies")
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
