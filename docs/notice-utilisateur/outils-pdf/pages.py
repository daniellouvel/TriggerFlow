"""Trouve la page de chaque entrée du sommaire dans le PDF généré (première passe)."""
import json
import sys

import fitz

pdf, entries_file, out = sys.argv[1:4]
entries = json.load(open(entries_file, encoding="utf-8"))
doc = fitz.open(pdf)
texts = [" ".join(p.get_text().split()) for p in doc]

# Le sommaire contient tous les titres : le corps commence à la page de la première section du chapitre 1.
REPERE = "Photo de goutte d'eau"
start = next((i for i, t in enumerate(texts) if REPERE in t), None)
if start is None:
    sys.exit(f"Repère « {REPERE} » introuvable : si ce texte du chapitre 1 a changé, corriger REPERE dans pages.py.")

res = {}
cur = start
for e in entries:
    title = " ".join(e["title"].split())
    found = None
    for i in range(cur, len(texts)):
        if title in texts[i]:
            found = i
            break
    if found is None:
        print("INTROUVABLE", title)
        continue
    res[e["id"]] = found + 1  # numéro de page imprimé = index + 1 (la couverture compte comme page 1)
    cur = found
json.dump(res, open(out, "w"), indent=1)
print("pages trouvées:", len(res), "/", len(entries), "début après sommaire: page", start + 1)
if len(res) != len(entries):
    sys.exit("Certains titres sont introuvables dans le PDF : le sommaire serait incomplet.")
