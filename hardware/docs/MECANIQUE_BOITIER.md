# Mécanique et boîtier (carte principale TriggerFlow_V3)

Notes du 30/10/2026. Boîtier imprimé en 3D (FDM), paroi de 1,5 à 2 mm. Les valeurs sont des estimations tirées des plans des fabricants (±0,4 mm), à confirmer sur la carte réelle avant d'imprimer le boîtier complet.

## Débord des connecteurs par rapport au bord de la carte

| Connecteur | Débord de la face avant | Source |
|---|---|---|
| USB-C J101 (TYPE-C-31-M-12) | 1,2 à 1,5 mm (recommandé par le plan : 0,6 à 0,9 mm) | Plan « PCB layout » : fentes du blindage à 2,07 mm du bord recommandé ; sur la carte elles sont à 1,46 mm |
| RJ45 J11 à J61 (HX-RJ45 90 5631-1x1) | environ 2,6 mm | Plan : profondeur 15,75 mm, rangée de broches à 5,4 mm de l'arrière, trous de positionnement à 4,32 mm de la rangée ; sur la carte les trous (3,5 mm, NPTH) sont à 3,395 mm du bord |

Le débord de l'USB-C est meilleur pour un boîtier de 1,5 à 2 mm que la valeur recommandée : avec le bord de la carte sur la face intérieure de la paroi, la face avant est en retrait de 0 à 0,8 mm de la face extérieure. Les RJ45 sortent de la paroi de 0,6 à 1,1 mm. Aucune modification de l'empreinte n'est prévue.

## Découpes de la façade (impression 3D)

- Jeu de 0,3 à 0,4 mm de chaque côté (précision FDM d'environ 0,2 mm, trous souvent trop petits).
- RJ45 : environ 17 x 13,8 mm (connecteur 16,4 x 13,1 mm).
- USB-C : environ 9,2 x 3,4 mm minimum ; vérifier la cote du surmoulage de la fiche utilisée. Chanfrein de 0,5 mm sur l'ouverture pour guider la fiche.
- Partir de la plus petite dimension (on peut agrandir au cutter, pas rattraper un trou trop grand).
- Faire d'abord un essai d'impression de la façade seule avec les découpes.
- Paroi de 1,5 mm minimum autour de l'USB-C.

## Fixation

- Trous de fixation de la carte : 3,2 mm (NPTH). Prévoir des inserts filetés M3 ou des vis taraudantes.
- Jeu de 0,5 mm entre la carte et la paroi, sauf côté connecteurs (bord de carte sur la face intérieure de la paroi).

## Antenne Wi-Fi (module ESP32-S3-WROOM-1)

- Le guide Espressif demande 15 mm de dégagement dans toutes les directions autour de l'antenne dans le boîtier final.
- L'antenne est dans l'encoche du bord gauche de la carte (zone x de 1,14 à 7,14 mm, y de 58,2 à 76,2 mm). Garder cette zone libre : pas de paroi proche, de vis, de câble ni de pièce métallique.
- Tester le Wi-Fi avec le boîtier fermé.

## À faire

- Extraire les dimensions de la carte, les positions des connecteurs et des trous de fixation (en mm depuis un coin) pour le modèle 3D du boîtier.
- Jacks J71 à J84 (bord haut de la carte) : validés par l'utilisateur le 30/10/2026.
- Confirmer toutes les cotes avec la carte réelle avant l'impression finale.
