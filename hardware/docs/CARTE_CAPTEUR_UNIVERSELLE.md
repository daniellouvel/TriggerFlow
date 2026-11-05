# Carte capteur universelle (01/11/2026)

Une seule carte remplace les trois cartes filles Adaptateur, Photo et Audio. Elle se branche sur une entrée RJ45 de la carte principale et se configure pour un capteur en fermant des ponts et en soudant une résistance d'identification (RID). Version retenue par l'utilisateur : **version 6, ponts regroupés**. Elle n'est pas encore confirmée pour la fabrication.

## Version 6 retenue (carte universel_v6_compact)

- Projet EasyEDA TriggerFlow_V3. Schéma : Universel_V6_compact (page bb4150de0d980df8). PCB : 62a4fac385daa060.
- Taille : **30,6 x 33 mm** (contour réduit à droite, confirmé par l'utilisateur le 04/11/2026 ; 35 x 33 mm avant), deux couches, masse en plan sur les deux faces. 4 trous de 3,2 mm à x = −14,8 et +10,74 mm, y = ±13,8 mm (repère du PCB, contour de x = −17,5 à +13,1 et y = ±16,5). Paroi entre trou et bord : 0,76 mm à droite, 1,1 mm ailleurs ; à droite, une tête de vis M3 (5,5 mm) dépasse le bord de 0,4 mm : vis nylon, serrage léger. R4, R7, R8, C10, R13 à moins de 3 mm du bord : JLCPCB peut ajouter des rails de 5 mm.
- Un seul TLV9062 (U1) : la moitié A sert d'ampli photo ou de préampli audio selon les ponts, la moitié B fait l'enveloppe audio.
- Capteur déporté sur J2, JST XH 3 broches B3B-XH-A (LCSC C144394), soudé à la main : 1 = +5V, 2 = S, 3 = GND. Des ponts aiguillent S vers le circuit du mode choisi.
- Ponts JP4 à JP17 : empreintes 0603 nommées JP, hors BOM, fermées par une goutte d'étain ou une résistance de 0 Ω (C21189). Ils sont regroupés sur le bord gauche en deux colonnes de sept : JP4 à JP10 côté bord, JP11 à JP17 côté U1, dans l'ordre des numéros (pas de 2,5 mm).
- RID : barrette femelle 2 broches PM254V-11-02-H85 (LCSC C541849), résistance 1/4 W enfichée, pattes pliées au pas de 2,54 mm ; fil pour 0 Ω.
- Placement : C3 à 2,4 mm de la broche 8 de U1 ; contre-réaction R6, C5, R12, C9 à 3 à 5 mm de l'entrée de U1. Longueurs de piste : INP 20 mm, FB 33 mm (JP13 et JP17 sont dans la colonne de ponts, à environ 5 et 8 mm de U1). JP7 et JP9 sont tournés de 180° pour garder INP court.
- Légende des ponts et des codes RID sur la sérigraphie arrière.
- Vérifications faites : liste de connexions (47 repères, 24 nets, 0 écart), six modes par calcul de connexité, 24 nets routés, DRC EasyEDA à 0, rendus Gerber `docs/carte_universelle_v6_dessus.png` et `docs/carte_universelle_v6_dos.png`. Tous les repères JP sont présents ; un via passe sous le « 1 » de « JP13 » (via couvert de vernis, la sérigraphie s'imprime dessus). Quelques résistances montées par JLCPCB n'ont pas de repère faute de place.
- Un état antérieur plus petit (33 x 30 mm, ponts répartis près de leur circuit, FB 17,7 mm) reste dans le point de reprise EasyEDA « V6 avant regroupement des ponts ». En 33 x 33 mm avec ponts regroupés, le routage ne passait pas.

## Ponts et RID selon le capteur

| Usage | Capteur sur J2 | Ponts à fermer | RID |
|---|---|---|---|
| Photo, barrière laser | cathode de la photodiode sur S, anode sur GND | JP4, JP5, JP6, JP13 | 220 Ω |
| Photo, lumière ambiante | idem | JP4, JP5, JP6, JP13 | 910 Ω |
| Son par micro | sortie de l'électret sur S, masse sur GND | JP7, JP8, JP9, JP10, JP14, JP17 | 1,5 kΩ |
| Son par piézo | piézo entre S et GND | JP7, JP8, JP10, JP15, JP17 | 2,2 kΩ |
| Module Arduino | sortie sur S, alimentation sur +5V et GND | JP12 | 6,2 kΩ |
| PIR (module à sortie logique) | idem | JP12 | 3 kΩ |
| Contact sec | contact entre S et +5V | JP11, JP12 | 0 Ω |
| Émetteur IR | anode de la LED sur S, cathode sur GND | JP16 | 4,3 kΩ |

| Pont | Rôle |
|---|---|
| RID | identification entre les broches 7-8 du RJ45 et GND, valeur selon le capteur |
| JP4 | entrée + de l'ampli sur la polarisation photo (R4, R5, C4) |
| JP5 | contre-réaction photo R6 47 kΩ ∥ C5 10 pF |
| JP6 | sortie de l'ampli vers SIG (photo) |
| JP7 | entrée + de l'ampli sur l'entrée audio |
| JP8 | contre-réaction audio R12 100 kΩ ∥ C9 100 pF |
| JP9 | liaison du micro (C8) ; ouvert en mode piézo |
| JP10 | sortie enveloppe audio vers SIG |
| JP11 | S vers le filtre du contact sec (R17 2,2 kΩ et C13 100 nF vers GND) |
| JP12 | S vers SIG (module ou contact) |
| JP13 | S vers l'entrée − de l'ampli (photodiode) |
| JP14 | S vers la polarisation du micro (R11) et C8 |
| JP15 | S vers R10 (piézo) |
| JP16 | S vers R18 (220 Ω vers +5V, LED IR, environ 17 mA ; 100 Ω avant le 04/11/2026, trop de puissance pour une 0603) |
| JP17 | entrée − de l'ampli vers R13 + C10 (gain audio) ; ouvert en photo pour garder la vitesse (section 10 de `simulation/RESULTATS.md`) |

Une erreur de pont ne peut pas mettre +5V en court-circuit avec GND, mais le capteur ne fonctionnera pas.

## Codes d'identification

Les 12 codes de `simulation/codes_id.txt` ; la carte principale distingue chaque capteur par sa valeur de RID.

| Code | RID | Capteur sur la carte universelle |
|---|---|---|
| Contact sec | 0 Ω | contact sec |
| Laser | 220 Ω | photo, barrière laser |
| Barrière IR | 510 Ω | libre (réserve) |
| Lumière | 910 Ω | photo, lumière ambiante |
| Audio | 1,5 kΩ | micro |
| Piézo | 2,2 kΩ | piézo |
| PIR | 3 kΩ | PIR |
| Émetteur IR | 4,3 kΩ | LED IR |
| Module | 6,2 kΩ | module Arduino |
| Module 2 | 8,2 kΩ | libre (réserve) |
| Micro (module) | 12 kΩ | libre (réserve) |
| Hall | 18 kΩ | libre (réserve) |

## Précautions

- Photodiode : câble de moins de 20 cm, en paire torsadée. Avec C5 = 10 pF, l'ampli reste stable jusqu'à environ 50 pF de câble.
- Un seul pont d'aiguillage de S à la fois (JP12 à JP16 ; JP11 seulement avec JP12).
- Simulations (section 10 de `simulation/RESULTATS.md`) : photo à mi-hauteur en 0,43 à 0,49 µs avec JP17 ouvert ; enveloppe audio correcte. La longueur de FB de la version retenue (33 mm) n'a pas été simulée.

## Reste à faire

- Confirmer cette carte pour la fabrication, puis générer Gerber, BOM et CPL.
- Vérifier en 3D (RJ45, J2, trous M3) et adapter le boîtier à 30,6 x 33 mm (tête de vis qui dépasse à droite).
- Associer les codes RID aux modes dans le firmware.

## Historique des versions

Toutes dessinées le 01/11/2026 dans le projet EasyEDA TriggerFlow_V3 ; DRC à 0 sur chacune. Rendus des versions 3 à 5 supprimés le 01/11/2026 (sauvegarde Git du même jour, commit b5f16b9).

- **Version 1** (carte Universel_V1, 40 x 36 mm) : circuits Photo, Audio et Adaptateur repris tels quels, deux TLV9062, capteurs sur la carte, 8 ponts.
- **Version 2** (Universel_V2_8broches, 34 x 32 mm) : un seul TLV9062 partagé, capteurs déportés sur un connecteur XH 8 broches, 12 ponts.
- **Version 3** (Universel_V3_3broches, 36 x 34 mm) : connecteur capteur 3 broches, S aiguillé par ponts, JP17 ajouté, puis RID à la place de JP1 à JP3 et R2, R3.
- **Version 4** (Universel_V4_traversant, 60 x 55 mm) : même schéma en composants traversants (MCP6022, BAT85, cavaliers 2,54 mm), rien monté par JLCPCB. MCP6022 simulé : mêmes résultats que le TLV9062.
- **Version 5** (universel_v5_cavaliers, 40 x 36 mm) : CMS avec blocs de cavaliers 2 x 8 et 2 x 5, configuration sans soudure.
- Schémas un-capteur-seul tirés de la version 3 : Capteur_PHOTO, _MICRO, _PIEZO, _MODULE, _CONTACT, _LED_IR.
- Les trois cartes séparées (Adaptateur, Photo, Audio) et leurs exports sont archivés dans `docs/archive_cartes_separees/`.
