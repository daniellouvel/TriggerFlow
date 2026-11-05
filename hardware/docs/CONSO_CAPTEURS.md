# Consommation du module capteur, par variante

Calcul du 30/10/2026, sur le schéma des pages de variantes (voir `archive_cartes_separees/MODULE_CAPTEUR_EASYEDA.md`). Estimation par le calcul, rien n'est mesuré. Alimentation prise à 5,0 V (typique) et 5,25 V (maximum). Le courant est tiré du +5V de la carte principale, à travers le PTC SMD1206P020TF de chaque entrée (maintien 0,20 A à 25 °C, déclenchement 0,46 A).

## Données de pièces

- **TLV9062** : courant de repos 538 uA typique et 750 uA maximum par amplificateur à 5,5 V, 25 °C (800 uA sur toute la plage de température). Le boîtier contient 2 amplificateurs : 1,08 mA typique, 1,5 mA maximum (1,6 mA en température). Fiche TI, tableau « Electrical Characteristics ».
- **LED IR333C-A** : VF 1,2 V typique et 1,5 V maximum à 20 mA, 1,4 V typique à 100 mA ; courant continu maximum 100 mA. Fiche Everlight DIR-0000931.
- **Micro GMI6027P** : 500 uA typique sous 2 V (fiche du catalogue LCSC, non lue en détail).
- **Module PIR AM312** : environ 12 a 15 uA au repos (valeur courante du fabricant, fiche non lue).

## Résultat

| Variante | Typique | Maximum | Ce qui consomme |
|---|---|---|---|
| 1 Contact sec | 0 (contact ouvert), 1,6 mA (fermé) | 1,7 mA | R14 + R15 quand le contact est fermé : 5 V / 3,2 kohm |
| 2 Laser | 1,6 mA | 2,6 mA | Pont VBIAS 0,49 mA ; TLV9062 1,08 mA ; photocourant au plus 0,5 mA (limité par Rf de 10 kohm) |
| 3 Barrière IR | 1,6 mA | 2,2 mA | Idem, photocourant au plus 0,05 mA (Rf de 100 kohm) |
| 4 Lumière ambiante | 1,6 mA | 2,1 mA | Idem, photocourant au plus 5 uA (Rf de 1 Mohm) |
| 5 Son | 1,8 mA | 4,8 mA | Pont VMID 0,25 mA ; TLV9062 1,08 mA ; micro 0,5 mA (2,3 mA si R10 de 2,2 kohm voit le micro en court-circuit) ; sortie de l'enveloppe jusqu'à 0,5 mA sur R13 |
| 6 Piézo | 1,3 mA | 2,4 mA | Pont VMID 0,25 mA ; TLV9062 1,08 mA ; enveloppe jusqu'à 0,5 mA |
| 7 Mouvement PIR | 0,02 mA | 1,5 mA | Module AM312 ; sortie haute (environ 3 V) sur R15 de 2,2 kohm : 1,4 mA tant que le détecteur est déclenché |
| 8 Émetteur IR | 37 mA | 42 mA | R17 de 100 ohms en série avec la LED : (5 - 1,3 V) / 100 ohms ; maximum avec VF de 1,1 V et 5,25 V |

## Conclusions

- **Marge :** la variante la plus gourmande est l'émetteur IR avec 42 mA au maximum, soit 21 % du courant de maintien du PTC (0,20 A). Les autres variantes restent sous 5 mA. Le PTC ne déclenche pas, même en chaleur (le maintien baisse en température, mais reste largement au-dessus).
- **Budget du +5V :** six entrées en variante 8 consomment 252 mA au maximum, contre 1,2 A (6 x 0,2 A) supposé dans le budget du 29/10. Ce budget était donc très prudent.
- **Fusible F11 (200 mA) :** correct pour toutes les variantes.
- **Chute de tension :** le PTC et le câble ajoutent une chute de tension faible aux courants ci-dessus (moins de 0,1 V a 42 mA, résistance du PTC non lue sur la fiche). La variante 8 est la seule à surveiller.
- **A mesurer sur prototype :** courant réel de la LED IR (VF réelle), du micro et du module PIR.
