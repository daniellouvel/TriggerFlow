"""
TriggerFlow -- banc « dérive de l'horloge de la carte contre l'horloge du PC » (4 décembre 2026).

Principe : un programme qui boucle (LOOP -> DELAY 2 s -> LOOP) écrit un événement
`node_exec` dans le journal à chaque tour, avec une date `tick` en µs sur l'horloge de
la carte (compteur 32 bits, qui repasse à zéro toutes les 71,6 min : le script le
déroule). Le script vide le journal (`GET_LOG`) toutes les 0,1 s et date chaque
événement par l'heure du PC à laquelle il l'a lu (`time.time()`, horloge synchronisée
par NTP si le service Windows l'est). Cette date est fausse de 0 à 0,1 s, au hasard :
la pente d'une régression linéaire (tick de la carte contre heure du PC) moyenne ce
bruit. Elle donne le rapport entre les deux horloges, donc la dérive en ppm.

Ce que ça mesure : l'écart de fréquence entre le quartz de la carte et l'horloge du PC
pendant la mesure, à la température de la puce relevée. Ce que ça ne mesure pas : le
vieillissement, ni la dérive sur une autre plage de température. L'incertitude vient
de la régression (affichée) ; la précision de l'horloge du PC n'est pas vérifiée ici,
seulement comparée à `perf_counter()` (écart affiché).

Usage : python clock_drift_bench.py --duration 3600 --csv derive.csv
(éditeur PC fermé ; le PC ne doit pas se mettre en veille ; nécessite pyserial)
"""
import argparse
import math
import random
import time

import serial

from hardware_smoke_test import cmd, upload


def program():
    return {
        "version": 1, "name": "t_derive_horloge",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "LOOP", "params": {"count": 1000000}},
            {"id": 3, "type": "DELAY", "params": {"duration": 2000000, "unit": "us"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "continue"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 2, "port": "in"}},
        ],
    }


def regression(xs, ys):
    """Pente et son incertitude (1 sigma) de ys = a*xs + b."""
    n = len(xs)
    mx = sum(xs) / n
    my = sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs)
    sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    a = sxy / sxx
    b = my - a * mx
    res = [y - (a * x + b) for x, y in zip(xs, ys)]
    s2 = sum(r * r for r in res) / max(1, n - 2)
    return a, math.sqrt(s2 / sxx), math.sqrt(s2)


def report(label, pts):
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    if len(pts) < 10:
        print(f"{label} : trop peu d'événements ({len(pts)})")
        return None
    a, sa, sres = regression(xs, ys)
    # a = µs de la carte par seconde du PC : 1e6 si les horloges sont identiques
    ppm = (a / 1e6 - 1.0) * 1e6
    print(f"{label} : N={len(pts)}, durée {xs[-1] - xs[0]:.0f} s, pente {a:.4f} µs/s, "
          f"écart {ppm:+.2f} ppm (± {sa:.2f} ppm, 1 sigma), bruit résiduel {sres * 1e-3:.1f} ms")
    return ppm


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--duration", type=float, default=3600.0, help="secondes")
    ap.add_argument("--csv", default=None)
    args = ap.parse_args()

    pts = []       # (secondes PC depuis le début, ticks de la carte déroulés en µs)
    temps = []     # (secondes PC, °C)
    seen = set()
    last_raw = None
    wraps = 0
    with serial.Serial(args.port, 115200, timeout=0.05) as ser:
        time.sleep(0.5)
        print(f"Firmware {cmd(ser, {'cmd': 'GET_INFO'}).get('firmware_version')}")
        assert upload(ser, program())["ok"]
        cmd(ser, {"cmd": "GET_LOG"})  # vide le journal
        assert cmd(ser, {"cmd": "START"})["ok"]
        t_wall0 = time.time()
        t_perf0 = time.perf_counter()
        next_temp = 0.0
        try:
            while time.perf_counter() - t_perf0 < args.duration:
                t1 = time.perf_counter()
                r = cmd(ser, {"cmd": "GET_LOG"})
                t2 = time.perf_counter()
                t_mid = time.time() - t_wall0 - (t2 - t1) / 2
                for ev in r.get("events", []):
                    tick = ev["tick"]
                    key = (tick, ev.get("node_index"))
                    if key in seen:
                        continue
                    seen.add(key)
                    if last_raw is not None and tick < last_raw - 2 ** 31:
                        wraps += 1  # le compteur 32 bits est repassé par zéro
                    last_raw = tick
                    pts.append((t_mid, tick + wraps * 2 ** 32))
                if t_mid >= next_temp:
                    st = cmd(ser, {"cmd": "GET_STATUS"})
                    if "chip_temp_c" in st:
                        temps.append((t_mid, st["chip_temp_c"]))
                    next_temp += 60.0
                    print(f"  t={t_mid:6.0f} s  événements={len(pts)}  température={temps[-1][1] if temps else '?'} °C", flush=True)
                # Délai aléatoire : une période fixe se caler sur celle des événements (2 s)
                # et ferait une erreur de datation lentement variable, donc un biais de pente.
                time.sleep(max(0.0, random.uniform(0.06, 0.14) - (time.perf_counter() - t1)))
        finally:
            try:
                print("État final :", cmd(ser, {"cmd": "GET_STATUS"}))
                cmd(ser, {"cmd": "STOP"})
            except Exception as exc:
                print(f"STOP/GET_STATUS : {exc}")

    # Un événement lu n'est daté qu'à la lecture : on garde le premier de chaque tick.
    wall = time.time() - t_wall0
    perf = time.perf_counter() - t_perf0
    print(f"Horloge PC : time() {wall:.3f} s, perf_counter() {perf:.3f} s, écart {(wall - perf) / perf * 1e6:+.2f} ppm")
    if args.csv:
        with open(args.csv, "w", encoding="utf-8") as f:
            f.write("t_pc_s;tick_us\n")
            for t, y in pts:
                f.write(f"{t:.4f};{y}\n")
    report("Total", pts)
    half = len(pts) // 2
    report("1re moitié", pts[:half])
    report("2e moitié", pts[half:])
    if temps:
        print(f"Température de la puce : min {min(t[1] for t in temps):.1f}, max {max(t[1] for t in temps):.1f} °C")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
