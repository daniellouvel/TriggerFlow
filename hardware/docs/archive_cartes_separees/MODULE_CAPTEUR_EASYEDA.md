# Cartes capteur (trois cartes dédiées)

Fiche du 30/10/2026. Trois petites cartes se branchent sur les entrées RJ45 de la carte principale. Elles sont dessinées dans EasyEDA (projet TriggerFlow_V3), jamais fabriquées ni mesurées. L'ancienne carte universelle (8 variantes sur un PCB) a été supprimée le 01/11/2026 (encore dans la sauvegarde Git, commit b5f16b9). Archivé le 01/11/2026 : ces trois cartes sont remplacées par la carte capteur universelle (`docs/CARTE_CAPTEUR_UNIVERSELLE.md`) ; les exports et tableaux cités ici sont dans ce même dossier `docs/archive_cartes_separees/`.

Signaux du RJ45 : broches 1 et 2 = +5V, 3 et 6 = GND, 4 et 5 = SENS (signal du capteur), 7 et 8 = ID (résistance de code R1 vers la masse). Orientation de la broche 1 : voir `todo/CORRECTIONS.md` (ligne 22, validée par le plan et la convention RJ45, continuité à tester).

## Les trois cartes

| Carte | Projet EasyEDA | Usage | R1 (code ID) | Tableau | Exports |
|---|---|---|---|---|---|
| Adaptateur | « Board1 », PCB6 | Module Arduino tout fait, contact sec, émetteur IR | 0 Ω (contact), 3 kΩ (PIR), 4,3 kΩ (émetteur IR), 6,2 à 18 kΩ proposés pour les autres modules | `TABLEAUX_PCB6_ADAPTATEUR.html` | `fabrication_adaptateur_2026-10-30/` |
| Photo | « Board2 », PCB7 | Photodiode BPW34 : laser, barrière IR, lumière ambiante | 220 Ω | `TABLEAUX_PCB7_PHOTO.html` | `fabrication_photo_2026-10-30/` |
| Audio | « Board3 », PCB8 | Micro ou piézo, avec enveloppe | 1,5 kΩ | `TABLEAUX_PCB8_AUDIO.html` | `fabrication_audio_2026-10-30/` |

Dans chaque dossier d'export : Gerber (zip), BOM, CPL, et `assemblage_JLCPCB_partiel/` (BOM et CPL des seules pièces à faire monter par JLCPCB). Dans les tableaux, J1, C1 et C2 sont en rouge : ce sont les trois pièces communes à toutes les cartes.

## Carte Adaptateur (PCB6)

- **Rôle :** brancher un module Arduino (VCC, GND, OUT), un contact sec ou une LED IR sur le RJ45.
- **Toujours monté :** J1 (RJ45), C1 (10 µF), C2 (100 nF), R1 (code ID), R2 (100 Ω série sur SENS, sauf émetteur IR).
- **Module Arduino :** barrette H1 (1 = +5V, 2 = OUT, 3 = GND), R16 et JP5 en ponts de 0 Ω. Ne pas monter R15 ni C11 pour un module qui a sa propre résistance de tirage ou qui doit rester rapide ; R15 (2,2 kΩ) ne sert qu'au PIR et au contact sec.
- **Contact sec :** CN1 (XH 2 broches), R14 (1 kΩ), JP5, R15, C11 (filtre anti-rebond).
- **Émetteur IR :** D4 (IR333C) et R17 (100 Ω), sans R2.
- **PCB :** 30 x 29 mm depuis le 31/10/2026 (voir « Cartes resserrées » plus bas), DRC sans violation, 2 trous M3 aux coins du bas de part et d'autre du RJ45, plan de masse des deux faces. Schéma validé par l'utilisateur le 30/10/2026.

## Carte Photo (PCB7)

- **Schéma :** BPW34 (D1) en amplificateur de transimpédance avec le TLV9062 (U1, seconde moitié câblée), polarisation R5, R6, C4, découplage C5, contre-réaction R7 et C6, R2 en sortie.
- **Configuration unique :** R7 = 47 kΩ, C6 = 10 pF, R1 = 220 Ω pour le laser, la barrière IR et la lumière. Le gain et le seuil se règlent sur la carte principale (PGA et MCP4728), avec un préréglage par capteur. Si besoin, on change seulement R7 (10 kΩ pour plus de vitesse, 100 kΩ à 1 MΩ pour plus de gain).
- **Montage :** JLCPCB monte 12 pièces (J1, C1, C2, R1, R2, C5, U1, R5, R6, C4, R7, C6). À la main : D1 (traversante).
- **PCB :** 30 x 29 mm depuis le 31/10/2026, DRC sans violation, 2 trous M3 aux coins du haut.
- **À mesurer :** bande passante (400 à 475 kHz en simulation), stabilité avec la capacité de la BPW34 (environ 70 pF), retour après saturation avec un laser fort.

## Carte Audio (PCB8)

- **Schéma :** ampli TLV9062 autour d'une tension VMID de 2,5 V (R3, R4, C3), gain par R8 et C7, contre-réaction R7 et C6, puis enveloppe (C9, R12, D3, C10, R13) vers SENS par R2. **Depuis le 31/10/2026, R12 est reliée à VMID** (et non plus à GND) : la simulation montrait que, sur un choc de piézo, l'entrée de U1B descendait sous la masse avec 25 mA dans sa protection (10 mA admis). Conséquence : sortie SENS au repos à 2,5 V ; avec cette carte, le firmware règle le seuil au-dessus de 2,5 V (par exemple 2,7 V), le gain du PGA à 1 et coupe le tirage PU_EN. Détail : `simulation/RESULTATS.md`, section 8.
- **Configuration unique :** R1 = 1,5 kΩ, R8 = 4,7 kΩ (gain environ 22, compromis entre le micro et le piézo), R7 = 100 kΩ, C6 = 100 pF. Si un usage manque de gain ou sature, on change seulement R8 (1 kΩ pour le micro, 10 kΩ pour le piézo).
- **Deux entrées au choix, à souder à la main :** micro (M1, R10, C8) ou piézo (CN2, R11, D2). R11 et D2 sont indispensables avec un piézo (pointes de plusieurs volts).
- **Montage :** JLCPCB monte 20 pièces fixes. Détail dans le tableau.
- **PCB :** 30 x 29 mm depuis le 31/10/2026, DRC sans violation, 2 trous M3 aux coins du haut.
- **À mesurer :** gain réel, décroissance de l'enveloppe (environ 1 ms), niveau de repos, gros choc sur le piézo.

## Consommation

Voir `CONSO_CAPTEURS.md` (calculée sur les anciennes variantes, toujours valable : l'émetteur IR est le plus gourmand, 42 mA au maximum, contre 0,20 A de maintien du PTC).

## Relecture des Gerber (31/10/2026)

Rendu local des exports du 30/10 (cuivre dessus et dessous, sérigraphie, perçages). Dimensions mesurées sur la couche de contour : Adaptateur 43,2 x 36,0 mm, Photo 42,0 x 35,0 mm, Audio 50,7 x 39,0 mm (les valeurs « environ » plus haut étaient sous-estimées ; toutes restent sous 100 x 100 mm, au tarif minimal JLCPCB). Perçages de 0,305 mm (vias) à 3,5 mm, tous dans les capacités JLCPCB ; trous M3 de 3,2 mm et trous de positionnement du RJ45 de 3,5 mm en non métallisé. Plan de masse sur les deux faces, aucune piste coupée visible.

- **Photo (corrigé le 31/10/2026) :** la sérigraphie portait encore les textes de l'ancienne version à plusieurs variantes (« R7 SELON LA VARIANTE », « 510 BARRIERE IR », « 910 LUMIERE », « 220 LASER »), avec un risque de monter une mauvaise valeur. Remplacés par « PHOTO BPW34 », « R1 = 220 (CODE ID) » et « R7 = 47K ». Le repère « R1 », posé sur la pastille de C1, est remonté au-dessus de R1 comme ceux de C1 et C2. DRC à 0 violation, PCB enregistré. Gerber ré-exporté dans `fabrication_photo_2026-10-30/Gerber_Photo.zip` : comparé à l'ancien, seuls la sérigraphie du dessus et des numéros d'ouverture changent ; perçages identiques ; BOM et CPL inchangés.
- **Adaptateur (cosmétique) :** le texte « ADAPTATEUR » touche le contour du RJ45.
- **Audio :** conforme (« R1 = 1K5 », « MICRO M1 R10 C8 », « PIEZO CN2 R11 D2 »).

## Cartes resserrées (31/10/2026)

À la demande de l'utilisateur, les trois cartes ont été replacées et reroutées pour être plus petites (têtes de capteur plus faciles à placer près de la goutte). Schémas inchangés, prix JLCPCB inchangé (toujours sous 100 x 100 mm).

| Carte | Avant | Après | Surface |
|---|---|---|---|
| Adaptateur (PCB6) | 43,2 x 36,0 mm | 30 x 29 mm | -44 % |
| Photo (PCB7) | 42,0 x 35,0 mm | 30 x 29 mm | -41 % |
| Audio (PCB8) | 50,7 x 39,0 mm | 30 x 29 mm | -56 % |

Méthode pour chaque carte : point de reprise EasyEDA avant modification ; placement automatique sur un contour fixe (RJ45 au bord du bas, connecteurs et capteurs au bord du haut, zones interdites aux composants pour les trous M3) ; ancien routage effacé puis routage 2 couches (pistes de 0,25 mm, +5V en 0,5 mm), plans GND sur les deux faces avec vias de couture ; trous M3 non métallisés de 3,2 mm et textes de sérigraphie replacés dans le nouveau contour ; une via GND trop proche d'un trou du RJ45 supprimée (Photo, Audio) ; repères de sérigraphie cachés sous des pastilles replacés à côté de leur composant ; DRC à 0 ; PCB enregistré. Gerber, BOM et CPL ré-exportés dans les dossiers `fabrication_*_2026-10-30/` ; fichiers `assemblage_JLCPCB_partiel/` régénérés (mêmes pièces qu'avant : Photo 12, Audio 20, Adaptateur 4). Rendus des Gerber contrôlés à l'image. Les textes de la carte Audio sont maintenant sur six lignes (« AUDIO », « R1 = 1K5 », « MICRO : », « M1 R10 C8 », « PIEZO : », « CN2 R11 D2 ») et ceux de la carte Photo sur trois (« PHOTO », « R1 = 220 », « R7 = 47K »). Sur la carte Photo, le repère C2 touche légèrement sa pastille (pièce montée par JLCPCB, sans conséquence). La relecture du 31/10 ci-dessus porte sur les anciennes versions.

## Taille commune 30 x 29 mm et passage en 0603 (31/10/2026)

À la demande de l'utilisateur, les trois cartes ont la même taille, 30 x 29 mm, pour un seul boîtier et les mêmes entretoises. Les résistances et condensateurs passent de 0805 à 0603, comme sur la carte principale (BOM de `fabrication_2026-10-31/` : résistances toutes en 0603, un seul condensateur en 0805).

- **Pourquoi 30 x 29 mm :** la cible de 30 x 25 mm est impossible. Le RJ45 (19 x 16 mm, dont 13 mm sur la carte) et le TLV9062 (5 x 7,9 mm) ne rétrécissent pas. Essais de placement de l'Audio en 0603 : 25, 27 et 28 mm échouent (le RJ45 mord le TLV9062 ou les résistances de gain, ou le TLV9062 touche la zone du trou M3) ; 29 mm passe. En 0805, le minimum de l'Audio était 31 mm. La carte la plus contrainte (Audio) fixe donc la taille des deux autres.
- **Trous M3 :** centres à ±12,2 mm de l'axe et à 2,8 mm du bord, soit y = +11,7 mm (Photo et Audio, en haut) ou -11,7 mm (Adaptateur, en bas). Le boîtier porte donc quatre entretoises ; chaque carte en utilise deux. Une carte posée à l'envers ne tombe pas sur les mêmes trous.
- **Composants remplacés** (même valeur, même schéma, mêmes nets, contrôlés par la liste de connexions avant et après) : C1 10 µF C19702 (10 V X5R), C2/C4/C5/C10/C11 100 nF C14663, C6 100 pF C14858 (Audio) ou 10 pF C1634 (Photo), C3/C7/C8/C9 1 µF C15849, R1 1,5 kΩ C22843 (Audio), 220 Ω C22962 (Photo), R2/R17 100 Ω C22775, R3/R4/R11/R13/R5 10 kΩ C25804, R7 100 kΩ C25803 (Audio) ou 47 kΩ C25819 (Photo), R8 4,7 kΩ C23162, R9 1 MΩ C22935, R10/R15 2,2 kΩ C145170, R14 1 kΩ C21190, ponts 0 Ω C21189.
- **Points à surveiller :** le condensateur de 10 µF en 0603 ne tient que 10 V et perd de la capacité sous 5 V (utilisé en découplage, sans conséquence) ; les 1 µF ont un symbole plus large dans le schéma, relié par de courts fils de 5 unités ; stock des nouvelles références à vérifier au devis.
- **Méthode :** composants remplacés dans chaque schéma, import dans le PCB (confirmé par l'utilisateur), placement automatique sur le nouveau contour, trous M3 déplacés, ancien routage effacé puis routage 2 couches, plans de masse des deux faces, textes de sérigraphie replacés à gauche (et à droite pour le piézo sur l'Audio) hors de l'emprise du RJ45, DRC à 0 sur les trois. Gerber, BOM, CPL et assemblage partiel régénérés (même répartition : Photo tout sauf D1, Audio tout sauf M1, R10, C8, CN2, R11, D2, Adaptateur J1, C1, C2, R2). Contours mesurés sur les Gerber : 30,0 x 29,0 mm pour les trois.
- **Restes :** les Gerber de l'Audio et de la Photo n'ont pas été regardés dans l'aperçu JLCPCB ; la sérigraphie « R1 = 1K5 » de l'Audio est conforme ; mesurer les trois cartes sur prototype comme avant.

## Reste à faire avant commande

- Vérifier le stock des pièces 0603 et des pièces traversantes ; chercher la référence LCSC de R1 pour les valeurs de l'adaptateur.
- Valider les codes ID dans le firmware (1,5 kΩ audio, 220 Ω photo, 6,2 à 18 kΩ pour les modules de l'adaptateur).
- Contrôle de continuité du RJ45 sur le premier exemplaire.
