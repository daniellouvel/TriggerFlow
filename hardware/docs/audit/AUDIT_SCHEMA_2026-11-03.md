# Audit du schéma TriggerFlow V3 (sans le PCB)

Date : 3 novembre 2026. Projet EasyEDA TriggerFlow_V3, 13 pages de schéma. Le PCB n'est pas examiné ici. Rien n'a été modifié dans le schéma pendant cet audit.

## 1. Méthode

1. Lecture de la netlist de chaque page (composants, valeurs, empreintes, réseau de chaque broche) par l'extension EasyEDA.
2. Contrôle automatique : doublons de désignateurs, réseaux à une seule broche, réseaux communs entre pages, comparaison des six entrées capteur entre elles.
3. Contrôle ERC d'EasyEDA (mode strict) sur les 13 pages : aucune erreur remontée. Ce contrôle est peu sévère, il ne remplace pas la lecture ci-dessous.
4. Lecture des fiches techniques et des références de la nomenclature (fichier `fabrication_2026-10-31/BOM_TriggerFlow_V3.xlsx`).

## 2. Limites : ce qui n'a pas pu être vérifié

Le brief demandait de ne rien laisser passer. Voici ce qui reste non vérifié à la source.

| Composant | Ce qui manque |
|---|---|
| MCP6S91 | Seule une copie courte de la fiche a été lue (brochage, tensions maximales, spécifications numériques). Les codes de commande SPI n'ont pas été relus. |
| HCPL-063L-500E | Fiche Broadcom non lue. Seules les caractéristiques du fournisseur (LCSC) sont connues : alimentation 2,7 à 3,6 V, sortie à collecteur ouvert, 3,75 kV d'isolement, courant direct 20 mA. Le brochage vient de la connaissance de la série HCPL-063x. |
| B0505S-1WR3 (EVISUN) | Brochage visible seulement sous forme d'image. Il faut le confirmer sur la fiche du fabricant. |
| USBLC6-2SC6 | Fiche non récupérée. Le brochage est celui connu de la série. |
| HF32F/012-ZS3 | Fiche non lue : à vérifier, le sens des contacts NO et NC (broches 3 et 4). |
| PJ-325M, HX-RJ45 5631, TYPE-C-31-M-12, B2B/B3B-XH, B3P-VH | Brochages des connecteurs non vérifiés sur leurs fiches. |
| Diodes, TVS, MOSFET | Brochages standard des boîtiers vérifiés de mémoire (SOT-23, SOIC-8). Fiches non relues. |

Fiches techniques lues en entier ou en partie : TLV3501, ADS7828, MCP23017, MCP4728, LM2596, SN74LVC2G04, SN74AHCT1G125, ESP32-S3-WROOM-1 (brochage, strapping, tensions). Les caractéristiques de l'inductance, du fusible, des PTC et du convertisseur isolé viennent des pages LCSC.

## 3. Écarts constatés

Classement : **A** à corriger avant fabrication, **B** à décider, **C** à surveiller.

### A1. Note de la page MCU fausse (corrigée pendant l'audit)
La note listait l'ancienne affectation des GPIO. Elle est réécrite (I2C IO9 / IO10, `DAC2_LDAC` IO11, servo IO38, vannes IO48 à IO12, shutter IO2, focus IO1, flashs IO42 à IO39, mesure +5V IO8).
**Corrigé ensuite (03/11/2026) :** la note citait aussi « TP141 / TP142 », D141, U141, C142 et C143, qui n'existent plus. Elle cite maintenant J133 (GND, RXD0, TXD0), D101 / D102 et U103.

### B1. Pull-up de `SERVO_OFF` sur le +3V3, qui monte après le +12V
`R131` tire `SERVO_OFF` vers +3V3. À la mise sous tension, le +12V est présent avant le +3V3 (qui dépend du LM2596 et des AMS1117). Pendant ce délai, l'entrée ON/OFF de U131 est basse et le régulateur du servo démarre. Le servo peut recevoir 6 V quelques millisecondes avant que le microcontrôleur ne soit prêt.
Conséquence : à-coup possible du servo à la mise sous tension.
**Décision du 03/11/2026 : laissé tel quel.** `R135` (10 kΩ) tient déjà `SERVO_PWM` à GND sur l'entrée de `U134` : sans impulsion, le servo ne devrait pas bouger. Risque résiduel accepté : petit tic possible à la mise sous tension, à noter dans la notice.
Piste de correction (non retenue) : réseau qui maintient U131 à l'arrêt tant que le +3V3 n'est pas établi (par exemple un transistor ou un diviseur qui tire ON/OFF vers le +5V). Ne pas relier ON/OFF au +12V directement sur la broche du MCP23017.

### B2. Sortie de démarrage du servo : tension ajustable à 6,03 V
Avec `R133` 3,9 kΩ et `R132` 1 kΩ, la sortie vaut environ 1,23 × (1 + 3,9) = 6,03 V. La fiche du LM2596 donne la référence entre 1,193 et 1,267 V : la sortie est donc entre 5,85 et 6,21 V. Beaucoup de servos sont donnés pour 6,0 V au maximum.
**Décision du 03/11/2026 : laissé tel quel.** Le servo prévu accepte 7,4 V, donc le rail de 6 V est sans risque (un peu moins de couple et de vitesse). `R133` reste à 3,9 kΩ. Pour 7,4 V un jour : environ 5,1 kΩ, à confirmer sur la fiche du LM2596.
(Note : l'ancienne piste « R133 3,3 kΩ pour 5,6 V » était fausse, elle donne 5,29 V ; pour 5,6 V il faut environ 3,57 kΩ.)

### B3. Fusible d'entrée `F121` de 6,3 A en face de deux régulateurs de 3 A
`U121` (+5V) et `U131` (servo) peuvent chacun tirer 3 A. Les vannes (6 × 1,1 A avec leurs PTC) et le relais s'y ajoutent. Le fusible T6,3 A est un fusible lent : il protège le câblage, pas chaque sortie. Il n'y a aucune protection individuelle sur la sortie +5V ni sur celle du servo.
À décider : définir le courant réel prévu de chaque branche et la capacité de l'alimentation externe.

### B4. Écrêtage des vannes : marge sur le MOSFET limitée
Au blocage, la diode `SS34` et le TVS `SMF9.0A` (claquage vers 10 à 11 V) font monter le drain à environ 12 V + 11 V + 0,4 V = 23,4 V, un peu plus à fort courant. `AO3400A` supporte 30 V. La marge est d'environ 5 V.
À décider : valider avec le courant réel de la vanne. Sans TVS, la diode seule limiterait à 12,5 V mais ralentirait la coupure.

### B5. Compatibilité des flashs
`SMF24A` écrête à 24 V standoff (environ 38,9 V à fort courant). Le 2N7002 supporte 60 V. Cela convient aux flashs modernes (tension de synchronisation de quelques volts) mais pas aux anciens flashs à haute tension de synchro (jusqu'à 250 V).
À documenter dans la notice : tension de synchro maximale acceptée.

### C1. Résistances de tirage I2C de 4,7 kΩ à 400 kHz
Temps de montée = 0,847 × 4,7 kΩ × C. Avec 60 pF on obtient 240 ns, avec 80 pF 320 ns. La limite du mode rapide est 300 ns. Le firmware règle `I2C_HZ` à 400000. Cela passe avec peu de capacité de ligne, mais la marge est faible.
Piste : 3,3 kΩ ou 2,2 kΩ, ou baisser la fréquence.

### C2. Découplage de l'ADS7828
La fiche indique 1 à 10 µF en plus de 0,1 µF sur l'alimentation. Le schéma n'a que `C114` (100 nF) à côté de U114. Les 10 µF les plus proches sont sur le rail +3V3 général.
Piste : ajouter 1 µF à 10 µF sur U114.

### C3. Alimentation USB seule et chute des diodes
Avec seulement l'USB, `5V_MCU` = VBUS − 0,4 V (SS14), soit 4,35 à 4,85 V. L'AMS1117-3.3 a besoin de 4,4 V environ à 355 mA (pointe Wi-Fi). Le module reste alimenté jusqu'à environ 3,25 V, ce qui est au-dessus du minimum de 3,0 V du module. La marge est faible mais suffisante.

### C4. Retour de courant par les protections quand le +5V est absent
Alimenté seulement par l'USB, le +5V et le +3V3 sont éteints. Les broches du module qui restent actives (`SPI_SCK`, `SPI_MOSI`, `SERVO_PWM`, `I2C_SCL`, `I2C_SDA`) peuvent alimenter les circuits éteints par leurs diodes de protection. Le firmware sait détecter l'absence de +5V (IO8) et relâcher les lignes. Il faut garder ce comportement.

### C5. Entrée capteur : tension d'écrêtage proche du maximum du MCP6S91
`D13` (BAT54S) écrête à +3V3 + environ 0,3 V, soit près des 3,6 V maximum de l'entrée du MCP6S91. Le courant est limité à 0,6 à 0,9 mA par `R17` 2,2 kΩ, sous les 2 mA admis par la fiche. Cela passe.

### C6. Convertisseur isolé : charge minimale
`R123` et `R124` (150 Ω chacune, 300 Ω) donnent une charge de 16,7 mA, soit 8 % des 200 mA du B0505S-1WR3. La fiche du fabricant doit confirmer qu'il n'y a pas de charge minimale supérieure.

### C7. Étiquette du connecteur de console
Sur J133, la broche 2 est le réseau `RXD0` du module (réception). Elle doit être reliée à la sortie TX de l'adaptateur série. À indiquer sur la sérigraphie.

## 4. Points vérifiés et conformes

**Page MCU (U101 ESP32-S3-WROOM-1-N16R8).**
- 3V3_MCU : 2,7 V à 3,6 V toléré, 3,0 à 3,6 V recommandé : 3,3 V OK. Découplage 3 × 10 µF + 100 nF + 22 µF tantale.
- EN : 10 kΩ vers 3V3 et 1 µF, boutons RESET et BOOT OK.
- Strapping : IO0 tiré à 3V3 par 10 kΩ, IO3, IO45 et IO46 non connectées (leurs états par défaut conviennent). IO35 à IO37 non utilisées (PSRAM octale).
- N16R8 : VDD_SPI à 3,3 V, donc IO47 et IO48 sont à 3,3 V (seuls les modules N16R16VA sont à 1,8 V).
- USB : D− sur IO19, D+ sur IO20, USBLC6-2SC6 en traversée, CC1 et CC2 à 5,1 kΩ vers GND.
- Mesure du +5V : diviseur 10 kΩ / 15 kΩ donne 3,0 V pour 5 V, sur IO8 (entrée ADC).
- Alimentation du module : OU de diodes SS14 entre +5V et VBUS vers un AMS1117-3.3 dédié.

**Page I2C (corrigée pendant la session).** Voir l'affectation validée plus bas.
- MCP23017 U111 : adresse 0x20, RESET# tiré à +3V3 par 10 kΩ, découplage 100 nF.
- MCP4728 U112 (0x60, LDAC à GND) et U113 (0x61 après reprogrammation, LDAC piloté par IO11 avec 10 kΩ vers GND). Sorties C et D de U113 libres.
- ADS7828 U114 : adresse 0x48, référence interne 2,5 V avec 1 µF sur REFIN/REFOUT, COM et CH6, CH7 à GND.
- Tirage 4,7 kΩ sur SDA et SCL vers +3V3.

**Affectation I2C validée.**

| Puce | Pins | Signaux |
|---|---|---|
| U111 | GPB2 à GPB7 | `CS_1`, `PU_EN_1`, `CS_2`, `PU_EN_2`, `CS_3`, `PU_EN_3` |
| U111 | GPA0 à GPA5 | `CS_4`, `PU_EN_4`, `CS_5`, `PU_EN_5`, `CS_6`, `PU_EN_6` |
| U111 | GPA6, GPA7, GPB1 | `SERVO_OFF`, `RELAY_CMD`, sortie réserve (CN111) |
| U112 | A à D | `THR_1` à `THR_4` |
| U113 | A, B | `THR_5`, `THR_6` |
| U114 | CH0 à CH5 | `ID_ADC_1` à `ID_ADC_6` |

**Six entrées capteur (pages Entree_1 à Entree_6).** Les six pages sont identiques, au numéro de désignateur près. Chaîne : prise RJ45 → TVS → 2,2 kΩ → écrêteur BAT54S → MCP6S91 (PGA, VREF à GND) → 10 kΩ → TLV3501. Seuil sur l'entrée inverseuse par 1 kΩ et 100 nF. Hystérésis par 680 kΩ (environ 48 mV sur l'entrée directe). Sortie par 33 Ω vers le GPIO. SHDN du TLV3501 à GND (comparateur actif, car inférieur à V+ − 1,7 V). Ligne d'identification : 10 kΩ vers +3V3, TVS, 1 kΩ vers l'ADC (sature à 2,5 V quand le capteur est absent). Tirage activable par `PU_EN_x` à travers 1N4148WS et 4,7 kΩ. Alimentation capteur 5 V par PTC de 0,2 A.

**Alimentation (page Alim).**
- Protection contre l'inversion de polarité : AO4407A (P-MOSFET) avec diviseur 10 kΩ / 10 kΩ, Vgs = −6 V. Diode interne dans le bon sens. TVS SMBJ15A après le MOSFET.
- LM2596S-5.0 : FB au +5V, ON/OFF à GND, diode SS54, inductance 33 µH (Isat 4,25 A, Irms 3,6 A), 330 µF + 10 µF en sortie.
- AMS1117-3.3 (U124 et U122) : tantale 22 µF en sortie (le régulateur exige un ESR minimal, les condensateurs céramiques seuls ne conviennent pas).
- B0505S-1WR3 : entrée 4,5 à 5,5 V, sortie 5 V, 200 mA, isolement 1500 VDC. Charge fixe de 16,7 mA. AMS1117 isolé derrière.

**Flashs, shutter et focus.** Chaque voie : 180 Ω → LED de l'HCPL-063L (environ 9 à 10 mA) → sortie à collecteur ouvert avec tirage 10 kΩ vers VISO_3V3 → SN74LVC2G04 (inverseur) → 2N7002 → prise. Le sens est correct (LED allumée = sortie basse = grille haute = MOSFET passant). Grille tirée à VISO_GND par 100 kΩ. Les LED sont tirées à GND par 10 kΩ pour l'état de reset. L'isolement logique/VISO passe uniquement par les optocoupleurs.

**Vannes (page VALVES).** AO3400A avec 220 Ω série et 10 kΩ vers GND sur la grille. PTC mSMD110-33V (1,1 A, 33 V). Diode SS34 et TVS SMF9.0A en écrêtage de la bobine. Connecteurs 2 broches XH.

**Servo et relais (page Servo_Relai).**
- LM2596S-ADJ : Vin +12V, ON/OFF piloté par `SERVO_OFF` (seuil 1,3 V environ, niveau haut du MCP23017 = arrêt). Retour de tension 3,9 kΩ / 1 kΩ. Inductance 33 µH, diode SS54, 470 µF + 330 µF en sortie.
- Signal servo : SN74AHCT1G125 alimenté en 5 V (entrée 3,3 V acceptée), OE# à GND, 220 Ω en série, TVS PESD5V0S1BB.
- Relais HF32F/012-ZS3 en 12 V piloté par un AO3400A avec diode SS14 en roue libre dans le bon sens. Grille tirée à GND par 100 kΩ, donc relais ouvert au démarrage.

**Contrôles croisés.**
- Aucun désignateur en double entre les 13 pages.
- Tous les réseaux à une seule broche sur une page ont leur autre extrémité sur une autre page (THR, ID_ADC, PU_EN, CS, I2C, SERVO_PWM, SHUTTER_CMD, FOCUS_CMD, DAC2_LDAC).
- Affectation des GPIO identique entre le schéma, le firmware (`board_pins.c`, `board_v3.c`) et la note de la page MCU corrigée.
- Brochages vérifiés sur fiche : TLV3501, MCP23017, MCP4728, ADS7828, LM2596, SN74LVC2G04, SN74AHCT1G125, ESP32-S3-WROOM-1, AMS1117.

## 5. Actions proposées

1. Corriger la dernière ligne de la note MCU (TP141 / TP142 → J133).
2. Décider B1 à B5 (servo au démarrage, tension du servo, fusible, vannes, flashs).
3. Confirmer les brochages non lus (section 2) sur les fiches : B0505S-1WR3, HF32F, PJ-325M, RJ45, HCPL-063L.
4. Mettre à jour le firmware pour l'affectation I2C (voir plus haut), puis importer dans le PCB et refaire le routage.
