#!/usr/bin/env python3
"""Analyse d'une capture sigrok/PulseView (.sr) du LHT00SU1 pour TriggerFlow.

Deux mesures, sur N occurrences, avec min / max / moyenne / écart-type /
p50 / p95 / p99 (format du tableau docs/09-strategie-test-timing.md §9.4) :

  latence : front sur la voie REF -> premier front sur la voie CIBLE
      python analyse_sr.py capture.sr latence --ref D1 --ref-front desc \
             --cible D2 --cible-front mont
      Signale les fronts REF sans réaction et les fronts CIBLE sans entrée.
      Avec --cible-front tous, chaque impulsion de sortie compte deux fronts :
      le second apparaît comme « sans front associé ».

  largeur : durée des impulsions d'une voie (niveau haut ou bas)
      python analyse_sr.py capture.sr largeur --voie D2 --niveau haut

  periode : intervalle entre fronts successifs d'une voie (jitter d'un DELAY)
      python analyse_sr.py capture.sr periode --voie D4 --front mont

Voies : D0..D7 (ou 0..7). Fronts : mont, desc, tous.
L'incertitude de l'instrument (1 période d'échantillonnage) est rappelée
dans le résultat : à 12 MHz, 83 ns ; à 24 MHz, 42 ns.
Option --csv fichier.csv : écrit chaque mesure (µs) pour la garder.

Seules les voies logiques sont lues (la voie analogique est ignorée).
Dépendance : numpy.
"""
import argparse
import configparser
import re
import sys
import zipfile

import numpy as np


def lire_sr(chemin):
    with zipfile.ZipFile(chemin) as z:
        meta = configparser.ConfigParser()
        meta.read_string(z.read("metadata").decode())
        sec = next(s for s in meta.sections() if s.startswith("device"))
        d = meta[sec]
        txt = d.get("samplerate", "").strip()
        m = re.match(r"([\d.]+)\s*([kMG]?)Hz", txt)
        if m:
            f = float(m.group(1)) * {"": 1, "k": 1e3, "M": 1e6, "G": 1e9}[m.group(2)]
        else:
            f = float(txt)
        unit = int(d.get("unitsize", "1"))
        base = d.get("capturefile", "logic-1")
        noms = {}
        for k, v in d.items():
            mm = re.fullmatch(r"probe(\d+)", k)
            if mm:
                noms[v] = int(mm.group(1)) - 1
        morceaux = sorted(
            (n for n in z.namelist() if n == base or n.startswith(base + "-")),
            key=lambda n: int(n.rsplit("-", 1)[1]) if n != base else 0,
        )
        if not morceaux:
            sys.exit("Aucune donnée logique dans la capture.")
        brut = b"".join(z.read(n) for n in morceaux)
    data = np.frombuffer(brut, dtype=np.uint8)
    if unit > 1:
        data = data.reshape(-1, unit)[:, 0]  # D0..D7 dans le premier octet
    return f, data, noms


def indice_voie(v, noms):
    if v in noms:
        return noms[v]
    m = re.fullmatch(r"[Dd]?(\d+)", v)
    if not m:
        sys.exit(f"Voie inconnue : {v} (voies : {', '.join(noms)})")
    return int(m.group(1))


def fronts(data, bit, sens):
    s = (data >> bit) & 1
    d = np.diff(s.astype(np.int8))
    if sens == "mont":
        idx = np.nonzero(d == 1)[0]
    elif sens == "desc":
        idx = np.nonzero(d == -1)[0]
    else:
        idx = np.nonzero(d != 0)[0]
    return idx + 1, s


def stats(us, f, titre, csv=None):
    if len(us) == 0:
        print(f"{titre} : aucune mesure.")
        return
    us = np.asarray(us, dtype=float)
    p = np.percentile(us, [50, 95, 99])
    print(f"\n{titre}")
    print(f"  N          {len(us)}")
    print(f"  min        {us.min():10.3f} µs")
    print(f"  max        {us.max():10.3f} µs")
    print(f"  moyenne    {us.mean():10.3f} µs")
    if len(us) > 1:
        print(f"  écart-type {us.std(ddof=1):10.3f} µs")
    print(f"  p50        {p[0]:10.3f} µs")
    print(f"  p95        {p[1]:10.3f} µs")
    print(f"  p99        {p[2]:10.3f} µs")
    print(f"  pic-à-pic  {us.max() - us.min():10.3f} µs")
    print(f"  résolution instrument : ±{1e6 / f:.3f} µs ({f / 1e6:g} MHz)")
    if csv:
        np.savetxt(csv, us, fmt="%.4f", header="us", comments="")
        print(f"  mesures écrites dans {csv}")


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("fichier")
    sub = ap.add_subparsers(dest="mode", required=True)
    a = sub.add_parser("latence")
    a.add_argument("--ref", required=True)
    a.add_argument("--ref-front", default="desc", choices=["mont", "desc", "tous"])
    a.add_argument("--cible", required=True)
    a.add_argument("--cible-front", default="mont", choices=["mont", "desc", "tous"])
    a.add_argument("--fenetre-ms", type=float, default=50.0,
                   help="au-delà, le front de référence est compté comme raté")
    b = sub.add_parser("largeur")
    b.add_argument("--voie", required=True)
    b.add_argument("--niveau", default="haut", choices=["haut", "bas"])
    c = sub.add_parser("periode")
    c.add_argument("--voie", required=True)
    c.add_argument("--front", default="mont", choices=["mont", "desc", "tous"])
    for p in (a, b, c):
        p.add_argument("--csv")
    args = ap.parse_args()

    f, data, noms = lire_sr(args.fichier)
    print(f"{args.fichier} : {len(data)} échantillons à {f / 1e6:g} MHz "
          f"({len(data) / f:.3f} s)")

    if args.mode == "latence":
        r, _ = fronts(data, indice_voie(args.ref, noms), args.ref_front)
        c, _ = fronts(data, indice_voie(args.cible, noms), args.cible_front)
        if len(c) == 0:
            sys.exit(f"Aucun front {args.cible_front} sur {args.cible} : la sortie n'a pas "
                     f"bougé ({len(r)} front(s) {args.ref_front} sur {args.ref}).")
        fen = int(args.fenetre_ms * 1e-3 * f)
        j = np.searchsorted(c, r)  # premier front cible >= front ref
        ok = j < len(c)
        d = np.full(len(r), -1, dtype=np.int64)
        d[ok] = c[j[ok]] - r[ok]
        # un front cible ne doit servir qu'une fois : le front ref suivant
        # doit arriver après la réaction, sinon c'est un rebond ou un raté
        if len(r) > 1:
            # le dernier front n'a pas de suivant : borne à un intervalle
            # médian, sinon un front cible parasite plus tard lui serait attribué
            suivant = np.append(r[1:], r[-1] + int(np.median(np.diff(r))))
            ok &= (d >= 0) & (d <= fen) & (c[np.minimum(j, len(c) - 1)] < suivant)
        else:
            ok &= (d >= 0) & (d <= fen)
        rates = int((~ok).sum())
        stats(d[ok] * 1e6 / f, f,
              f"Latence {args.ref} ({args.ref_front}) -> {args.cible} ({args.cible_front})",
              args.csv)
        if rates:
            print(f"  {rates} front(s) de référence sans réaction dans {args.fenetre_ms} ms "
                  "(rebond, raté ou fin de capture)")
        # fronts cible qui ne répondent à aucun front de référence : la sortie
        # a bougé sans entrée (déclenchement parasite), ou avant le premier
        # front de référence capturé
        orphelins = len(c) - len(np.unique(c[j[ok]]))
        if orphelins:
            print(f"  {orphelins} front(s) {args.cible} sans front {args.ref} associé "
                  "(sortie sans entrée, ou avant le début de la capture)")
    elif args.mode == "largeur":
        bit = indice_voie(args.voie, noms)
        m, _ = fronts(data, bit, "mont")
        dsc, _ = fronts(data, bit, "desc")
        debut, fin = (m, dsc) if args.niveau == "haut" else (dsc, m)
        j = np.searchsorted(fin, debut)
        ok = j < len(fin)
        stats((fin[j[ok]] - debut[ok]) * 1e6 / f, f,
              f"Largeur des impulsions {args.niveau}es sur {args.voie}", args.csv)
    else:
        e, _ = fronts(data, indice_voie(args.voie, noms), args.front)
        stats(np.diff(e) * 1e6 / f, f, f"Période entre fronts ({args.front}) sur {args.voie}",
              args.csv)


if __name__ == "__main__":
    main()
