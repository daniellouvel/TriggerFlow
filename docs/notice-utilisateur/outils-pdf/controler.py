"""Contrôle le PDF fabriqué et le compare à celui du dépôt.

Usage : python controler.py nouveau.pdf [ancien.pdf]
Code de sortie 1 si un numéro de page est faux ou si un titre est isolé en bas de page.
Les différences avec l'ancien PDF sont seulement signalées : elles sont normales après une correction.
"""
import os
import sys

import fitz

nouveau = fitz.open(sys.argv[1])
images = sum(len(p.get_images()) for p in nouveau)
print(f"Pages : {len(nouveau)}, images : {images}")
erreurs = 0


def probleme(texte):
    global erreurs
    erreurs += 1
    print("PROBLÈME :", texte)


# Numéro imprimé en bas de chaque page (la couverture n'en a pas).
for i, p in enumerate(nouveau):
    pied = fitz.Rect(0, p.rect.height - 56, p.rect.width, p.rect.height)
    if i and p.get_text(clip=pied).split() != [str(i + 1)]:
        probleme(f"page {i + 1} : numéro de bas de page faux")

# Sommaire : numéro imprimé contre page réellement visée par le lien.
debut = min(l["page"] for p in nouveau for l in p.get_links() if l.get("page", -1) >= 0)
liens = 0
for i in range(1, debut):
    for l in nouveau[i].get_links():
        if l["from"].height < 5:  # reste d'un lien coupé entre deux pages, sans texte
            continue
        liens += 1
        mots = nouveau[i].get_text(clip=l["from"]).split()
        if not mots or mots[-1] != str(l.get("page", -1) + 1):
            probleme(f"sommaire, page {i + 1} : {' '.join(mots)!r} mène à la page {l.get('page', -1) + 1}")
if not liens:
    probleme("aucun lien trouvé dans le sommaire")
print("Liens du sommaire vérifiés :", liens)

# Dernière ligne de chaque page : un titre ne doit pas y rester seul.
for i in range(debut, len(nouveau)):
    p = nouveau[i]
    lignes = [
        l
        for b in p.get_text("dict")["blocks"]
        if b["type"] == 0
        for l in b["lines"]
        if 60 < l["bbox"][1] < p.rect.height - 56 and "".join(s["text"] for s in l["spans"]).strip()
    ]
    if not lignes:
        continue
    derniere = max(lignes, key=lambda l: l["bbox"][3])
    texte = "".join(s["text"] for s in derniere["spans"]).strip()
    taille = max(s["size"] for s in derniere["spans"])
    gras = [("bold" in s["font"].lower()) for s in derniere["spans"] if s["text"].strip()]
    if taille >= 14 or (taille >= 11.2 and any(gras)):
        probleme(f"page {i + 1} : titre isolé en bas de page : {texte!r}")
    elif all(gras):
        print(f"À regarder : page {i + 1} finit par une ligne en gras : {texte!r}")

if len(sys.argv) > 2 and os.path.exists(sys.argv[2]):
    ancien = fitz.open(sys.argv[2])
    print(f"PDF du dépôt : {len(ancien)} pages, {sum(len(p.get_images()) for p in ancien)} images")
    differentes = []
    for i in range(min(len(ancien), len(nouveau))):
        a, b = (d[i].get_pixmap(dpi=80) for d in (ancien, nouveau))
        if (a.width, a.height, a.samples) != (b.width, b.height, b.samples):
            differentes.append(i + 1)
    if differentes:
        print("Pages au rendu différent du PDF du dépôt :", ", ".join(map(str, differentes)))
    elif len(ancien) == len(nouveau):
        print("Rendu identique au PDF du dépôt, page par page.")
    else:
        print("Pages communes identiques, mais le nombre de pages a changé.")

print("Aucun problème trouvé." if not erreurs else f"{erreurs} problème(s) trouvé(s).")
sys.exit(1 if erreurs else 0)
