# Safe-Sync : adaptateur pour anciens flashs (tension de synchro > 24 V)

Fiche de conception du 30/10/2026. Statut : projet, rien n'est fabriqué ni mesuré.

## Pourquoi

La sortie flash de la carte est un MOSFET 2N7002 (60 V) protégé par une TVS SMF24A. Elle supporte 24 V au maximum. Un ancien flash peut présenter 100 à 400 V sur son contact de synchro, ce qui détruirait la carte. Le Safe-Sync est un petit boîtier externe : la carte commande une LED, et un photo-MOS isolé ferme le contact du flash.

## Ce que fournit la carte (vérifié sur le PCB)

Prise J81 (même brochage pour J82 à J84) : pin 5 (pointe) = `FLASH_n`, pin 1 (manchon) = `VISO_GND`, pin 3 (bague) non reliée. La carte ferme seulement un contact entre pointe et manchon. Aucune alimentation ne sort par la prise : le boîtier a sa propre pile.

## Schéma

```
 pile CR2032 (+) - R 330 ohms - LED du photo-MOS - pointe  -+
                                                            +- prise jack (carte)
 pile (-) ------------------------------------- manchon  --+

 broches 3-4 du photo-MOS - câble de synchro du flash (sans polarité)
```

- Le courant doit entrer par la pointe et sortir par le manchon (côté carte) : c'est le sens où le MOSFET conduit.
- La carte ne voit jamais plus de 3 V.
- Résistance : (3,0 V - 1,25 V) / 330 ohms = 5,3 mA environ. À confirmer avec la fiche (courant d'essai du retard annoncé).

## Photo-MOS candidats (400 V, SOP-4, catalogue LCSC)

| Pièce | Retard d'établissement (catalogue) | Isolation | Remarque |
|---|---|---|---|
| AQY214S (Panasonic) | 210 us | 1,5 kV | Le plus rapide, marque d'origine |
| GAQY214S (SUPSiC) | 230 us | 1,5 kV | Équivalent, moins cher |
| TAQY214S (WUXI TOP) | 500 us | 5 kV | Plus lent, meilleure isolation |

Sortie sans polarité, 100 à 150 mA maximum. Écartées : LAA110 (3 ms, trop lent), TLP222A et TLP3475 (50-60 V).

Confirmé pour l'AQY214S sur la datasheet Panasonic (`datasheets/AQY21xS_Panasonic.pdf`, tableau des caractéristiques) : tension de charge 400 V, résistance passante 25 ohms typique, courant LED recommandé 5 mA, chute LED 1,14 V à 5 mA, retard d'établissement 0,21 ms typique et **0,5 ms maximum** (dispersion d'une pièce à l'autre), retard de coupure 0,04 ms typique, courant de fuite 1 uA maximum, résistance d'isolation 1 000 Mohms à 500 V continu. La résistance de 330 ohms donne (3,0 - 1,14) / 330 = 5,6 mA : conforme. Le retard de 0,5 ms maximum est le plafond à retenir pour la compensation du firmware ; mesurer la valeur réelle. Non lues : datasheets de GAQY214S et TAQY214S.

## Schéma EasyEDA (30/10/2026)

Carte « Board3 » du projet TriggerFlow_V3, schéma « Schematic5 », page P1 (séparée de Board1). Pas de PCB dessiné.

| Repère | Pièce | Rôle |
|---|---|---|
| J1 | PJ-325M | Entrée jack mono : pointe pin 5 (TIP), manchon pin 1 (SLEEVE) |
| BT1 | CR2032-D1 (support, + sur 1 et 2, - sur 3) | Pile 3 V |
| R1 | 330 ohms, 0603 | Limite le courant de LED à 5,6 mA |
| U1 | AQY214S | Photo-MOS : LED broches 1 (anode) et 2 (cathode), sortie broches 3 et 4 |
| J2 | KF301-5.0-2P | Bornier de sortie vers le câble de synchro du flash |

Réseaux : BAT_PLUS (BT1 + et R1.2), LED_A (R1.1 et U1.1), TIP (U1.2 et J1.5), SLEEVE (J1.1 et BT1 -), FLASH_A (U1.3 et J2.2), FLASH_B (U1.4 et J2.1). Réseaux vérifiés sur la netlist du schéma. Broches J1 2, 3, 4 non connectées.

PCB (30/10/2026) : « PCB3 » de Board3, 2 couches, contour 52 x 40 mm, 5 composants sur la couche du dessus, 7 pistes de 0,5 mm, DRC sans erreur. Côté commande (U1.1, U1.2, R1, pile, J1) et côté flash (U1.3, U1.4, J2) séparés de 7 mm environ (entraxe du boîtier SOP-4), aucune piste commande sous ou entre les broches côté flash. Reste à contrôler en 3D : sens de la face avant de J1 (côté bord droit) et de l'entrée de fils de J2, ajustement du contour (la carte est plus grande que nécessaire), trous de fixation, textes de sérigraphie.

Mise à jour du 30/10/2026 : bornier J2 retourné (entrées de fils vers l'extérieur) ; broche 1 de J2 sur U1.3, broche 2 sur U1.4 ; pistes du flash sur le dessus, sans via ; DRC sans erreur, netlist PCB et schéma identiques (noms automatiques $1N27 et $1N26). Support de pile CR2032-D1 sans modèle 3D dans la bibliothèque.

Contour réduit à 51 x 26,5 mm (x de 1,5 à 52,5 mm, y de -12,5 à -39 mm). Deux trous de fixation non métallisés de 3,2 mm (vis M3) en (6 ; -34) et (46 ; -31) mm. DRC sans erreur. Sérigraphie du dessus ajoutée : « SAFE-SYNC » (10 ; -30), « FLASH / 250V MAX » près de J2, « CARTE » près de J1, « + » à côté des broches 1 et 2 de BT1, « - » à côté de la broche 3. Non vérifiée à l'image (l'aperçu de l'outil n'affiche pas ces textes) : à contrôler dans EasyEDA.

Changement de pièce (30/10/2026) : l'AQY214S (LCSC C60936) n'est pas disponible, l'AQY214SZ (C2152082) non plus. U1 est remplacé par l'**AQY214SX (LCSC C719755)**, même puce Panasonic, même datasheet (`AQY21xS_Panasonic.pdf` couvre S, SX et SZ), bobine dans l'autre sens. Empreinte SOP-4_L4.4-W4.3-P2.54-LS6.8 (rangées à 6,54 mm entre centres de pastilles) : U1 replacé en (24,23 ; -20) mm, rotation 90, pistes côté flash raccourcies, DRC sans erreur. La fiche LCSC annonce 2 A de courant de charge, probablement une erreur : retenir 100 mA (datasheet Panasonic). Stock du C719755 à confirmer au moment de la commande.

Attention : le bornier KF301-5.0-2P est donné pour 250 V maximum. La limite de tension du flash passe donc de 350 V à 250 V avec ce bornier. Pour 350 V, choisir un bornier ou des cosses prévus pour au moins 400 V.

## Limites à écrire dans la notice

- Tension de synchro du flash <= 350 V, à mesurer au multimètre avant le premier branchement.
- Courant de pointe <= 100 mA.
- Retard à mesurer au prototype (dépend du courant LED et de la température) ; il est quasi constant, donc compensé dans le firmware en déclenchant plus tôt.
- Le firmware ne doit pas laisser la sortie fermée : la pile se vide à 5 mA environ tant que le contact est fermé.
- Flash récent (tension de synchro <= 24 V) : brancher directement, sans Safe-Sync.

## À faire

1. Datasheet de l'AQY214S téléchargée (fait le 30/10/2026). Reste à télécharger celle de la pièce de remplacement si besoin.
2. Fixer la résistance série et le support de pile ; dessiner le schéma définitif du boîtier.
3. Mesurer le retard réel (oscilloscope : sortie carte contre contact du flash).
4. Mesurer la tension de synchro des flashs concernés.
