# Contrôle complet du 04/11/2026 : carte principale V3 et carte capteur Universel_V6_compact

But : une seule fabrication. Ce contrôle reprend le schéma (principe et brochage, comparés aux datasheets de `docs/datasheets/`) puis le PCB, sur le projet EasyEDA `TriggerFlow_V3` tel qu'il est ouvert le 04/11/2026.

Méthode : netlist complète extraite d'EasyEDA (V3 : 334 composants, 193 réseaux ; V6 : 48 composants), lecture composant par composant, calculs à partir des valeurs des datasheets, DRC EasyEDA, lecture des positions de pastilles et des distances de découplage par l'API. Les audits du 02 et du 03/11 (`AUDIT_*.md`) restent valables ; ce document ajoute ce qu'ils n'avaient pas pu vérifier et ce qui a changé depuis.

## 1. Résumé

| Carte | Schéma | PCB | Prête à fabriquer |
|---|---|---|---|
| TriggerFlow V3 (principale) | aucune erreur de conception trouvée | DRC 0, aucune erreur trouvée | oui, avec les points d'attention du § 2.3 |
| Universel_V6_compact | 2 erreurs corrigées le 04/11 (§ 3.1) | DRC 0 ; contour 30,6 x 33 mm confirmé (§ 3.3) | oui, sous réserve des rails JLCPCB et du boîtier |

## 2. Carte principale V3

### 2.1 Vérifié conforme aux datasheets (nouveau par rapport au 03/11)

| Point | Vérification | Résultat |
|---|---|---|
| TLV3501, broche 8 SHDN | fiche TI : « shutdown pin low = active », à relier au négatif si inutilisée | à GND : conforme |
| HCPL-063L, courant LED | ITH max 5 mA, IFH recommandé 5 à 15 mA, VF max 1,75 V ; ESP32-S3 : 40 mA à VOH ≥ 2,64 V | 180 Ω : environ 7,5 mA au pire cas, 10 mA typique : conforme |
| HCPL-063L, sens logique | LED allumée = sortie basse ; inverseur LVC2G04 ; 2N7002 | commande haute = flash déclenché ; repos bas (10 kΩ) = flash au repos : conforme |
| Jacks PJ-325M | plan XKB : 1 = manchon, 3 = bague, 5 = pointe | flash sur pointe/manchon ; appareil : pointe = déclenchement, bague = mise au point : conforme |
| Relais HF32F (forme C) | plan de perçage de la fiche : bobine 7,6 mm, commun à 12,7 mm, contacts à 12,7 − 1,5 et 12,7 + 2,54 mm | pastilles du PCB à 7,62 / 12,70 / 11,2 / 15,24 mm : conforme |
| USBLC6-2SC6 | 1/6 = I/O1, 3/4 = I/O2, 5 = VBUS, 2 = GND | conforme |
| B0505S | brochage standard 1 −Vin, 2 +Vin, 3 0 V, 4 +Vo ; Cout recommandé 10 µF ; régulation donnée de 10 à 100 % de charge | 10 µF (C130) ; précharge 300 Ω (16,7 mA) + LDO + optos ≥ 20 mA : conforme |
| AO4407A (inversion) | Rds(on) < 17 mΩ à VGS = −6 V, VGS max ±25 V | pont 10 k / 10 k : VGS = −6 V à 12 V ; tient jusqu'à 50 V d'entrée : conforme |
| AO3400A (vannes, relais) | VDS 30 V, Rds(on) < 48 mΩ à 2,5 V, VGS(th) 0,65 à 1,45 V | conforme ; voir 2.3 pour la marge en tension |
| SMF9.0A | VBR 10,0 à 11,1 V, VC 15,4 V à 13 A | crête de drain ≈ alimentation + 11,5 V à 1 A |
| SMF24A (flashs) | VBR 26,7 à 29,5 V, VC 38,9 V ; 2N7002 tient 60 V | conforme pour les flashs de moins de 24 V |
| LM2596 ADJ (servo) | R1 entre 240 Ω et 1,5 kΩ ; ON/OFF : bas = marche | R132 = 1 kΩ, 6,03 V ; SERVO_OFF haut = arrêt : conforme |
| Inductances SMDRI129-330 | 33 µH, 4,25 A | ≥ 3 A du LM2596 : conforme |
| AMS1117 | chute max 1,3 V à 0,8 A | voir 2.3 (3V3_MCU) |
| ADS7828 | ref interne 2,5 V, adresse 1001 0 A1 A0 | 0x48, C115 1 µF : conforme |
| MCP4728 | changement d'adresse : front descendant de LDAC pendant le 2e octet | U112 (LDAC à GND) ne peut pas changer d'adresse, U113 (LDAC sur IO11) si : conforme |
| Brochages CI | WROOM-1, MCP23017 SSOP-28, MCP4728 MSOP-10, ADS7828 TSSOP-16, MCP6S91, TLV3501, LVC2G04, AHCT1G125, LM2596, AMS1117, BAT54S | tous relus broche par broche : conformes |
| Connecteur capteur RJ45 | 1-2 +5V, 3-6 GND, 4-5 signal, 7-8 ID, 9-10 blindage | identique sur la carte principale et la V6 |
| Antenne WROOM | encoche de 7,6 mm au bord gauche | l'antenne est presque entièrement au-dessus de l'encoche |
| Découplage (distance pastille à pastille) | ESP32 broche 2 : 2,3 mm (10 µF) et 2,6 mm (100 nF) ; MCP23017, MCP4728 x2, ADS7828 : 1,1 à 2,5 mm ; MCP6S91 et TLV3501 : 2,3 à 2,7 mm ; HCPL : environ 5 mm ; B0505S : 3,6 mm (10 µF) | conforme |
| DRC EasyEDA | | 0 violation |

### 2.2 Erreurs de conception

Aucune trouvée.

### 2.3 Points d'attention (pas des erreurs, à connaître avant de commander)

1. **Alimentation du module en USB seul.** 5V_MCU = VBUS − SS14 (0,35 à 0,45 V). Avec un VBUS de 4,75 V et le Wi-Fi en émission (environ 0,5 A), l'AMS1117 (chute jusqu'à 1,3 V) peut sortir environ 3,0 V, la limite basse du module. Sans Wi-Fi, ou avec le +12V branché, pas de problème. Si le Wi-Fi doit marcher en USB seul, un régulateur à faible chute (par exemple AP2112K ou AP7361C) serait plus sûr. Rien à changer si le Wi-Fi ne sert qu'avec le 12 V.
2. **Condensateurs céramiques d'entrée des LM2596 éloignés.** U121 : le 470 µF est à 8,3 mm de la broche VIN, mais les 10 µF et 100 nF (C122 à C124) sont à environ 23 mm. U131 : 10 à 15 mm. La fiche demande un condensateur d'entrée près du régulateur. Le LM2596 commute lentement (150 kHz) et le plan 12 V interne aide ; risque faible, à vérifier à l'oscilloscope (bruit sur +5V).
3. **Marge en tension des MOSFET de vanne.** Crête de drain ≈ 12 V + 11,5 V ≈ 24 V (30 V max). Avec une alimentation de 15 V, environ 27 V. Ne pas alimenter au-dessus de 15 V.
4. **Démarrage du servo.** Le LM2596 du servo démarre avant que le +3V3 tire SERVO_OFF à l'état haut (la broche ON/OFF basse ou en l'air = marche). Le 6 V apparaît quelques millisecondes à la mise sous tension, sans signal de commande (R135 tient SERVO_PWM bas). Un servo ne bouge pas sans impulsions ; à observer au premier essai.
5. **Flashs anciens.** Les SMF24A conduisent au-dessus de 26,7 V. Un flash ancien à haute tension de synchro (100 à 250 V) doit passer par la carte Safe-Sync, sinon les TVS chauffent ou claquent.
6. **Prises RJ45 capteur.** Un câble croisé met +5V sur GND (seul le fusible réarmable de 200 mA protège). Un câble réseau ou un injecteur PoE branché par erreur peut détruire l'entrée. Le marquer sur le boîtier.
7. **Retard fixe de l'entrée.** R17 2,2 kΩ et C12 100 pF ajoutent environ 0,5 µs de montée. C'est un retard constant, pas une gigue : sans effet sur la photo de gouttes, à compter dans le calcul des délais.

## 3. Carte capteur Universel_V6_compact

### 3.1 Erreurs à corriger avant fabrication

**A1. Commutateur SW1 en trop dans le schéma. CORRIGÉ le 04/11/2026 : SW1 supprimé, DRC du PCB à 0.** Un interrupteur DIP 8 positions DSHP08TSGER (SW1, 16 broches) est dans le schéma, sans aucune broche reliée, et absent du PCB. Le DRC signale donc « PCB and schematic netlist does not match ». Il vient sans doute de l'essai de version à interrupteurs, abandonné. À supprimer du schéma (ou à câbler si on reprend l'idée), sinon la BOM exportée le contiendra.

**A2. R18 (100 Ω, 0603) surchargée en mode émetteur IR. CORRIGÉ le 04/11/2026 : R18 = 220 Ω 0603 (0603WAF2200T5E), 17 mA, 0,064 W ; même empreinte, même place, importé dans le PCB.** Courant de la LED : (5 V − 1,3 V) / 100 Ω ≈ 37 mA, soit 0,137 W dans R18. Une 0603 standard est donnée pour 0,1 W. Corrections possibles : R18 en 1206 (0,25 W), ou 150 Ω en 0805 (25 mA, 0,09 W), ou 220 Ω (17 mA) si la portée suffit.

### 3.2 Principe vérifié

| Mode | Fonctionnement | Résultat |
|---|---|---|
| Photo (JP4, JP5, JP6, JP13) | ampli de transimpédance 47 kΩ ∥ 10 pF, polarisation de 0,108 V (R4/R5), photodiode en légère polarisation inverse ; sortie de 0,108 V à 5 V ; JP17 ouvert pour la vitesse | conforme, seuil firmware 1,65 V |
| Micro (JP7, 8, 9, 10, 14, 17) | électret polarisé par 2,2 kΩ, liaison 1 µF, gain 22 (1 + 100k/4,7k), bande 34 Hz à 16 kHz, puis détecteur de crête U1B + BAT54 | enveloppe au repos à 2,5 V ; seuil firmware 2,7 V au gain 1 : cohérent |
| Piézo (JP7, 8, 10, 15, 17) | 10 kΩ + écrêtage BAT54S aux rails | conforme (simulation § 10) |
| Module, PIR (JP12) | S directement sur SIG | conforme |
| Contact sec (JP11, JP12) | 2,2 kΩ et 100 nF vers GND, contact vers +5V | conforme ; rebonds filtrés à l'ouverture (220 µs) |
| Identification | RID entre 7-8 et GND, 10 kΩ vers 3,3 V sur la carte principale | conforme aux 12 codes du firmware |
| TLV9062 | 1,8 à 5,5 V, entrées et sortie rail à rail ; brochage SOIC-8 relu | conforme à 5 V |

Le gain programmable de la carte principale doit rester à 1 en audio : l'enveloppe repose à 2,5 V, un gain de 2 sature l'entrée. Le firmware le fait déjà (gain 1, seuil 2,7 V).

### 3.3 PCB

- **Contour modifié depuis la documentation. Contour 30,6 x 33 mm confirmé par l'utilisateur le 04/11/2026, doc mise à jour.** Le PCB mesure maintenant **30,6 x 33 mm** (x de −17,5 à 13,1 mm), et les trous de droite sont passés à x = 10,74 mm. La doc (`CARTE_CAPTEUR_UNIVERSELLE.md`) indique 35 x 33 mm avec des trous à ±14,8 mm. Le trou de droite laisse 0,76 mm de matière jusqu'au bord, et une tête de vis M3 (5,5 mm) déborde du bord. À confirmer ou à corriger, puis mettre la doc et le boîtier à jour.
- **Composants CMS à moins de 3 mm du bord** (règle d'assemblage du projet) : R8 (1,5 mm), R7, C7, C10, R13, R4 (environ 2 mm). JLCPCB peut demander des rails de bord, ou refuser.
- Pistes 0,25 mm, +5V en 0,5 mm, vias 0,3 / 0,6 mm, plans de masse sur les deux faces : conformes aux règles JLCPCB 2 couches.
- Aucune protection contre les décharges sur J2 : en mode photo, la broche S va directement sur l'entrée − de l'ampli (par JP13). Une PESD5V0S1BB sur S, comme sur la carte principale, protégerait le TLV9062 quand on manipule le capteur. Recommandé, pas obligatoire.

## 4. Ce qui n'a pas été vérifié

- Cuivre coulé : la prévisualisation ne lit pas le remplissage. Il faut refaire le remplissage puis relancer le DRC avant chaque export (règle du projet).
- Orientation des composants polarisés dans l'aperçu d'assemblage JLCPCB (diodes, tantales, électrolytiques) : à contrôler à l'écran au moment de la commande.
- Stock et références LCSC.
- Tout ce qui se mesure seulement sur la carte réelle (bruit, échauffement, gigue) : voir `MISE_EN_ROUTE.md`.

## 5. Actions proposées

1. Fait : SW1 supprimé (A1).
2. Fait : R18 = 220 Ω (A2).
3. V6 : décider du contour (30,6 ou 35 mm), revoir les trous de droite et les composants près du bord, puis mettre la doc à jour.
4. V6, recommandé : PESD5V0S1BB sur S (J2).
5. V3 : aucune modification obligatoire. Option : ajouter un 10 µF céramique au plus près de la broche VIN de U121.

## 6. Points du rapport JLCDFM acceptés (export du 04/11/2026)

Les rapports étaient `DFM_JLCDFM_V3_2026-11-04_1700.pdf` et `DFM_JLCDFM_V6_2026-11-04_1736.pdf` (PCB et SMT), non gardés dans ce dépôt (10 Mo, régénérables depuis JLCPCB). Le concepteur les a relus point par point le 04/11/2026 et a accepté les familles d'écarts suivantes. Cette liste vient du README de la commande ; le nombre exact de cas, les positions et la raison de chaque acceptation sont dans les PDF, qui sont des images (pas de texte à extraire).

| Famille | Carte | Remarque |
|---|---|---|
| Vias de masse sous l'ESP32 | V3 | acceptées |
| Vias de masse près des blindages RJ45 | V3 | acceptées |
| Ponts de masque au pas fin | V3 et V6 | acceptés (règle du projet : pont de masque 0,10 mm au minimum, voir `docs/Documentation_JLCPCB/Regles_TriggerFlow.md`) |
| Sérigraphie rognée | V3 et V6 | acceptée |
| Écarts des modèles 3D JLCPCB (SMT) | V3 et V6 | acceptés ; contrôle visuel de l'aperçu 3D à la commande |

À compléter : pour chaque famille, le nombre de cas et la raison, en relisant les deux PDF.
