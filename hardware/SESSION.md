# SESSION.md : reprise du travail TriggerFlow (état au 29/10/2026, fin de session)

Ce fichier permet de reprendre le travail dans une nouvelle session Claude Code. Chaque information est étiquetée :
- **[Vérifié]** : relevé dans un fichier, dans EasyEDA ou dans une datasheet pendant la session.
- **[Décidé]** : validé par l'utilisateur dans la conversation.
- **[Hypothèse]** : non validé, à confirmer avant d'agir.

> **Nettoyage du 04/11/2026** (sauvegarde préalable : commit `e4df17d`). Le dossier ne garde que la dernière version validée : instantané `TriggerFlow_V3/projet_easyeda/TriggerFlow_V3_valide_2026-11-04.epro` et fichiers de fabrication `TriggerFlow_V3/fabrication_2026-11-04/`. Les chemins cités plus bas (`baseline_2026-10-29/`, `fabrication_2026-10-31/`, `reference_github_*`, dossiers KiCad `TriggerFlow/` et `TriggerFlow_V2/`) n'existent plus que dans le commit `e4df17d` de l'ancien dépôt `TriggerFlow-hard`. Détail dans `README.md`.

> **Import du 05/11/2026 dans le dépôt `TriggerFlow`** (dossier `hardware/`, branche `import-hardware`). Le niveau `TriggerFlow_V3/` a disparu : tout chemin `TriggerFlow_V3/xxx` cité dans ce fichier se lit maintenant `hardware/xxx` (ex. `docs/BROCHAGE.md`, `todo/CORRECTIONS.md`). Les fichiers de commande JLCPCB sont dans `fabrication/2026-11-04/` (rapports DFM PDF non gardés). L'historique Git de `TriggerFlow-hard` n'est pas repris, et le tag `carte-v3-validee-2026-11-04` non plus. Firmware et éditeur PC sont dans ce même dépôt : voir `firmware/` et `pc-editor/`. Les sections 1 à 11 ci-dessous datent d'avant cet import et sont conservées telles quelles, sauf les mentions du firmware corrigées.

## 0. Pour démarrer la nouvelle session

- Dossier de travail à utiliser : `D:\dev\photo\TriggerFlow` (matériel dans `hardware/`, firmware dans `firmware/`, éditeur PC dans `pc-editor/`). Lien matériel-firmware : `hardware/docs/BROCHAGE.md`. Les anciens lanceurs `TriggerFlow.bat` et `TriggerFlow.ps1` (flux KiCad, commande `claude code --project` obsolète) n'ont pas été repris. **Ne pas travailler depuis `D:\dev\o2\OXY-LD3`** : c'est un autre projet (firmware de calibration O2, ESP32-S3, PlatformIO) dont le `CLAUDE.md` n'a aucun rapport avec TriggerFlow. [Vérifié]
- Langue : l'utilisateur demande des réponses en français, sans mélange de mots anglais (mémoire utilisateur, vérifiée dans `MEMORY.md`). [Vérifié]
- Méthode demandée par l'utilisateur : travailler pas à pas, montrer ce qui va être fait et **attendre sa validation avant toute modification**. [Décidé]
- Outils utilisés : le serveur MCP `easyeda-copilot` (extension EasyEDA Copilot 1.3.2 dans le client EasyEDA, version MCP 1.3.2). Au démarrage : `list_easyeda_instances`, puis `select_easyeda_instance`. L'identifiant d'instance change à chaque reconnexion d'EasyEDA. [Vérifié]
- Projet EasyEDA de travail : **`TriggerFlow_V3`**, identifiant `aed24908bc194096b1f061e6a548d16d`, espace Personal. Vérifier avec `get_current_project_info` que c'est bien le projet ouvert avant d'écrire quoi que ce soit : l'import d'un projet fait basculer EasyEDA dessus. [Vérifié]

## 1. Objectif et état actuel

### Objectif [Décidé]
Mener à une commande de fabrication chez JLCPCB (PCB 4 couches et assemblage complet par JLCPCB, minimum 2 exemplaires) la carte TriggerFlow : boîtier de déclenchement haute vitesse pour la photographie, après un audit complet du schéma et du PCB et correction pas à pas. L'utilisateur veut « mettre toutes les chances de son côté » avant la commande, parce que deux exemplaires minimum coûtent cher en cas d'erreur.

### État du projet EasyEDA `TriggerFlow_V3` au dernier contrôle [Vérifié]
- Schéma : 13 pages (MCU, Servo Relai, SHUTTER_FOCUS, FLASH, I2C, VALVES, Alim, Entree_1 à Entree_6), 328 composants, 328 désignateurs uniques. ERC EasyEDA : `true` (propre) après l'ajout des tantales C139, C140, C141 (page Alim et page MCU).
- PCB `TriggerFlow` : 175 x 125 mm, 4 couches (TOP, INNER_1, INNER_2, BOTTOM), 328 composants, **855 vias**, 21 zones de cuivre avec 21 remplissages, contour avec encoche d'antenne sur le bord gauche. **DRC EasyEDA : 0 violation** (dernier contrôle du 29/10/2026 en fin de session, après les modifications de l'utilisateur sur le bloc d'entrée 12 V, les remplissages et les vias de suture). **Dernier instantané : `baseline_2026-10-29/easyeda_project/TriggerFlow_V3_apres_goulot_12V.epro`.**
- Le PCB et le schéma ont la même liste de composants et la même netlist (le DRC ne signale plus « PCB and schematic netlist does not match »).
- Règles de routage du PCB : identiques à la sauvegarde `baseline_2026-10-29/pcb/regles_routage_2026-10-29.json` (à l'exception du nom de l'entrée de réseau renommée `$40N179`). [Vérifié]
- Firmware : **déjà bien avancé** (correction du 05/11/2026 : « non commencé » était faux, le firmware vit dans `firmware/` de ce dépôt, voir § 3). Aucune commande de fabrication passée. Aucun fichier n'a été commité dans git par cette session.

### Ce qui n'est PAS à jour [Vérifié]
- Les exports de fabrication dans `baseline_2026-10-29/fabrication/` (Gerber, BOM, CPL) datent d'**avant** les six pull-downs : 319 composants, sans R813 à R816, R77, R78. Ils sont à régénérer avant toute commande.

### Corrigé en fin de session [Vérifié]
- `TriggerFlow_V3/README.md` réécrit : 13 pages, 325 composants, 49 PDF, état à jour, exports de fabrication signalés comme périmés, renvoi vers `SESSION.md`.
- `docs/datasheets/INDEX.md` : « 49 PDF » (compte vérifié), et ajout des deux fiches officielles JST à la table.
- Nouvel instantané `TriggerFlow_V3_apres_nettoyage_segments.epro` (voir 5), pris après la suppression des deux segments en trop, avec DRC à 0 violation et 325 composants, 896 vias, 21 zones ; réseaux `FLASH_2` à 8 segments et `$40N179` à 4 segments au moment de la prise.

## 2. Architecture matérielle

Source des fonctions : lecture pin à pin des 13 pages du schéma EasyEDA (netlist par broche), README de la branche `v2-wroom` du dépôt GitHub pour l'intention de conception. Le projet EasyEDA a évolué depuis `v2-wroom` (voir 5).

### 2.1 Vue d'ensemble
- MCU : module nu **ESP32-S3-WROOM-1-N16R8** (U101, LCSC C2913202), 16 Mo flash, 8 Mo PSRAM octale. IO35, IO36, IO37 laissées libres (PSRAM). [Vérifié]
- 6 entrées capteurs identiques (pages Entree_1 à Entree_6, 25 composants chacune, comparées : aucune différence de valeur, d'empreinte ni de réseau). [Vérifié]
- 4 sorties flash et 1 sortie appareil photo (focus et shutter), isolées par optocoupleur, sur jacks PJ-325M. [Vérifié]
- 6 sorties électrovannes 12 V (MOSFET côté bas), 1 sortie servo (rail 6 V dédié, signal bufferisé), 1 relais contact sec. [Vérifié]
- Alimentation : bloc 12 V externe, protection inversion, 5 V (buck), 3,3 V (LDO), alimentation isolée VISO pour les sorties flash et caméra. [Vérifié]
- Connectique : 6 RJ45 blindés (capteurs), 5 jacks PJ-325M, JST XH (6 vannes plus servo), JST VH (relais), prise DC, USB-C, barrettes. [Vérifié]

### 2.2 Entrée capteur (×6, page Entree_n) [Vérifié sur Entree_1, identique sur les autres]
RJ45 (J11) : pins 1-2 `V5_CAPT_1` (+5 V via PTC F11), pins 4-5 `SENSOR_1`, pins 7-8 ligne ID, pins 3, 6, 9, 10 GND (9-10 : pegs de coque).
`SENSOR_1` : ESD D14 (PESD5V0S1BB), 1 MΩ vers GND (R18), 4,7 kΩ (R12) vers `PU_EN_1` par la diode D12 (1N4148WS), 2,2 kΩ (R17) vers `CLAMP_1`, clamp D13 (BAT54S série, pin 1 GND, pin 2 +3V3, pin 3 point milieu), 100 pF (C12).
`CLAMP_1` : MCP6S91 (U12, CH0, VREF = GND, gain par SPI, CS par `CS_1`), sortie vers R15 (10 kΩ) puis +IN du TLV3501 (U11).
Comparateur : seuil sur -IN par `THR_1` via R13 (1 kΩ) et C11 (100 nF) ; hystérésis par R20 (680 kΩ) de la sortie vers +IN ; sortie via R16 (33 Ω) vers `TLV_OUT_1`, GPIO du MCU. SHDN de U11 à GND (comparateur actif, vérifié sur la datasheet : actif si plus de 1,7 V sous V+).
Ligne ID : pull-up 10 kΩ (R14) vers +3V3, 1 kΩ série (R11), ESD D11, lecture par ADS7828 (`ID_ADC_1`).

### 2.3 Sorties flash et caméra (pages FLASH et SHUTTER_FOCUS) [Vérifié]
Chaîne par voie : commande MCU, résistance de 180 Ω, LED de l'opto HCPL-063L (cathode à GND, côté carte), sortie collecteur ouvert avec pull-up 10 kΩ vers `VISO_3V3`, inverseur SN74LVC2G04, MOSFET 2N7002 avec pull-down de grille 100 kΩ, TVS SMF24A sur la sortie, jack PJ-325M (pin 5 = signal pour les flashs et SHUTTER, pin 3 = FOCUS, pin 1 = `VISO_GND`, pins 2 et 4 non connectées avec flag No Connect). État de repos sûr : commande basse, MOSFET bloqué.
Les six pull-downs de 10 kΩ ajoutées par cette session sont sur les lignes `FLASH_1_CMD` à `FLASH_4_CMD`, `FOCUS_CMD`, `SHUTTER_CMD` (voir 6).

### 2.4 Vannes, servo, relais [Vérifié]
- Vannes (page VALVES) : GPIO, 220 Ω, grille AO3400A avec pull-down 10 kΩ, SS34 de roue libre (anode sur le drain), PTC mSMD110-33V côté +12V, JST XH 2 broches.
- Servo (page Servo Relai) : LM2596S-ADJ, retour R133 3,9 kΩ et R132 1 kΩ, soit environ 6,03 V **calculé avec Vref = 1,23 V (à confirmer dans `LM2596.pdf`)** ; ON/OFF tiré à +3V3 (arrêt par défaut), commandé par `SERVO_OFF`. Signal : SN74AHCT1G125 alimenté en +5V, 220 Ω, ESD ; JST XH 3 broches (1 signal, 2 V_SERVO, 3 GND).
- Relais : HF32F/012-ZS3, bobine entre +12V et le drain de l'AO3400A, SS14 de roue libre, pull-down 100 kΩ de grille, contacts vers un JST VH 3 broches. Le brochage numéroté du relais n'est pas lisible sur la datasheet : non vérifié.

### 2.5 Alimentation (page Alim) [Vérifié]
Prise DC HC-DC-007B-2.5 (30 V, 10 A d'après la fiche) vers fusible TA3VT6.3 (6,3 A) vers P-MOSFET AO4407A d'inversion (pont diviseur 10 kΩ / 10 kΩ sur la grille), TVS SMBJ15A, `+12V`. LM2596S-5.0 (33 µH, SS54) vers `+5V`, AMS1117-3.3 (U124) vers `+3V3`. Convertisseur isolé B0505S-1WR3 (U123) vers `$42N47`, AMS1117-3.3 (U122) vers `VISO_3V3`, précharge R123 + R124 = 440 Ω.

### 2.6 MCU, USB, bus (pages MCU et I2C) [Vérifié]
- USB-C J101 (TYPE-C-31-M-12), USBLC6-2SC6 (U102), CC1 et CC2 par 5,1 kΩ, OU de diodes SS14 (D101 : +5V, D102 : VBUS) vers `5V_MCU`, AMS1117-3.3 (U103) vers `3V3_MCU`, boutons EN et BOOT, header UART J133 (GND, RXD0, TXD0), diviseur 10 kΩ / 15 kΩ de surveillance du +5V sur IO8.
- GPIO : IO4, IO5, IO6, IO7, IO15, IO16 = `TLV_OUT_1` à `TLV_OUT_6` ; IO17 = SPI_SCK ; IO18 = SPI_MOSI ; IO9 = I2C_SCL ; IO10 = I2C_SDA ; IO11 = DAC2_LDAC ; IO48, IO47, IO14, IO21, IO13, IO12 = `GPIO_VALVE_1` à `GPIO_VALVE_6` ; IO38 = SERVO_PWM ; IO42, IO41, IO40, IO39 = `FLASH_1_CMD` à `FLASH_4_CMD` ; IO2 = SHUTTER_CMD ; IO1 = FOCUS_CMD ; IO19 et IO20 = USB D- et D+.
- **[Périmé, voir `TriggerFlow_V3/docs/BROCHAGE.md` : CS et PU_EN sont entrelacés sur le MCP23017]** I2C : MCP23017 (U111, adresse 0x20 : GPA0 à GPA5 = `CS_1` à `CS_6`, GPA6 = SERVO_OFF, GPA7 = RELAY_CMD, GPB1 = LED de statut, GPB2 à GPB7 = `PU_EN_1` à `PU_EN_6`), 2 × MCP4728 (U112 : `THR_1` à `THR_4`, U113 : `THR_5` et `THR_6`), ADS7828 (U114, adresse 0x48, `ID_ADC_1` à `ID_ADC_6`), pull-ups 4,7 kΩ. U112 et U113 ont toutes deux l'adresse 0x60 par défaut : la reprogrammation du second par LDAC est un point ouvert.

## 3. Architecture logicielle
- **Firmware : existant et avancé** (correction du 05/11/2026, l'ancienne mention « non commencé » était une erreur : cette session ne l'avait pas trouvé). Il vit dans `firmware/` (C portable `engine/` + `protocol/`, port ESP-IDF v6.0 dans `hal/esp32s3/`), l'éditeur PC dans `pc-editor/`. [Vérifié le 05/11/2026 par lecture du dépôt et de `CLAUDE.md`, sans compiler ni lancer les tests]
  - **Fait** : moteur de blocs (branches parallèles, jonctions, boucle, impulsions, PWM, état sûr au STOP, PAUSE/RESUME), protocole USB CDC (trames CRC-16, compilateur JSON vers IR, commandes UPLOAD/START/STOP/GET_LOG…), exécution sur DevKitC-1 réelle depuis le 17/09/2026, tests hôte avec HAL simulé.
  - **Écrit pour la carte V3, jamais testé sur la carte** : lecture des ID par ADS7828, MCP23017 (CS et PU_EN entrelacés), MCP4728 (second remis à 0x61), MCP6S91, servo (PWM sur IO38, alimentation 6 V coupée par SERVO_OFF). Build `idf.py -B build_v3` réussi le 04/11/2026, non flashé.
  - **Absent** : Wi-Fi, surveillance du blocage du servo. Aucune mesure de timing (phase 7).
- Intention décrite dans le README de la branche `main` du dépôt GitHub (non relue en détail sur `v2-wroom`) : Core 1 pour le temps réel (ISR sur les 6 entrées, `esp_timer` pour les sorties), Core 0 pour Wi-Fi/BLE, USB CDC, moteur de règles, NVS ; objectif de précision ±10 µs ; plancher d'environ 20 µs de l'`esp_timer` en mode ISR ; PWM par LEDC. [Hypothèse : intention de conception, non validée par du code]
- Pas de commande de compilation pour ce projet à ce stade.

## 4. Composants et valeurs critiques (relevés dans la BOM exportée du 29/10 et dans les datasheets)

| Réf. | Pièce (LCSC) | Valeur ou point critique |
|---|---|---|
| U101 | ESP32-S3-WROOM-1-N16R8 (C2913202) | Datasheet anglaise v1.8 dans `docs/datasheets`. Encoche d'antenne : pastilles du module à 1,0 mm de la découpe |
| U11 à U61 | TLV3501AIDR (C43484) | Alim 2,7 à 5,5 V, entrée jusqu'à (V+) - 0,2 V, SHDN actif si plus de 1,7 V sous V+, sortie push-pull |
| U12 à U62 | MCP6S91T-E/SN (C623801) | SOIC-8, VDD 2,5 à 5,5 V, VREF = GND |
| U71, U81, U83 | HCPL-063L-500E (C188704) | Collecteur ouvert, 3,3 V ou 5 V, entrée 5 mA suffisante (environ 10 mA avec 180 Ω) |
| Q71, Q72, Q81 à Q84 | 2N7002 (C8545, version CJ) | Commutation des flashs et de la caméra |
| D71, D72, D81 à D84 | SMF24A (C169430) | TVS 24 V sur les sorties flash et caméra |
| J71, J81 à J84 | PJ-325M (C2884942) | Jack à switchs. Pointe = pin 5, bague = pin 3 d'après le plan (voir 8) |
| J11 à J61 | HX-RJ45 90 5631-1x1 (C25168869) | Blindé, 8 trous au pas de 1,02 mm, pegs à 16,26 mm |
| Q91 à Q96 | AO3400A (C20917) | Vannes ; grille 3,3 V via 220 Ω |
| F91 à F96 | mSMD110-33V (C70119) | Maintien 1,10 A, déclenchement 2,20 A, 33 V |
| D91 à D96 | SS34 (C8678) | Roue libre des vannes |
| F11 à F61 | SMD1206P020TF (C20984) | Maintien 0,20 A à 25 °C, déclenchement 0,46 A, 24 V. À confronter à la consommation des capteurs |
| U121, U131 | LM2596S-5.0 et S-ADJ (C347421, C347423) | 3 A maximum |
| L121, L131 | SMDRI129-330MT (C2924828) | 33 µH, DCR 0,052 Ω, Isat 4,25 A, Irms 3,60 A |
| F121 | TA3VT6.3 (C3014144) | 6,3 A, 300 VAC |
| Q121 | AO4407A (C16072) | Protection d'inversion |
| J121 | HC-DC-007B-2.5 (C3010538) | 30 V, 10 A |
| U103, U122, U124 | AMS1117-3.3 (C6186) | **La datasheet demande 22 µF tantale en sortie ; le schéma n'a que des céramiques de 10 µF** |
| U123 | B0505S-1WR3 (C7465178) | 200 mA maximum, **20 mA de charge minimale**, 1500 VDC. La précharge du schéma ne fait que 440 Ω, soit environ 11 mA |
| U111 | MCP23017-E/SS (C506653) | I2C 0x20 |
| U112, U113 | MCP4728-E/UN (C108207) | Même adresse 0x60 par défaut |
| U114 | ADS7828E/250 (C701648) | I2C 0x48, référence interne 2,5 V |
| RELAY131 | HF32F/012-ZS3 (C3633) | Bobine 12 V (environ 320 Ω), contact 1RT 3 A / 30 VDC |
| CN91 à CN96, CN131 | JST B2B-XH-A, B3B-XH-A (C158012, C144394) | 3 A par contact |
| CN132 | JST B3P-VH (C160316) | Relais |
| J101 | TYPE-C-31-M-12 (C165948) | 5 A, 20 V |

BOM exportée du 29/10 : 60 lignes, 319 pièces, toutes avec un numéro LCSC ; elle est antérieure aux six pull-downs. Statut JLCPCB relevé dans le schéma : 59 références LCSC distinctes dont **38 étendues** (130 composants) et 21 de base (195 composants), voir `docs/audit/JLCPCB_basic_etendu_2026-10-29.md`. Le statut peut changer : le devis fait foi. [Vérifié]

## 5. Fichiers créés ou modifiés

Aucun fichier source de `D:\dev\o2\OXY-LD3` n'a été modifié. Dans `D:\dev\TriggerFlow-hard2` (dépôt git, branche `master`, rien commité par cette session, dossier `TriggerFlow_V3` non suivi) :

- `SESSION.md` (ce fichier).
- `TriggerFlow_V3/README.md` : présentation du dossier, état et règle de travail (corrigé en fin de session).
- `TriggerFlow_V3/todo/CORRECTIONS.md` : liste des corrections par gravité et **journal horodaté des modifications** (document de référence, à lire en premier).
- `TriggerFlow_V3/docs/audit/AUDIT_2026-10-29.md` : rapport d'audit schéma et PCB, avec contrôles par page.
- `TriggerFlow_V3/docs/audit/JLCPCB_basic_etendu_2026-10-29.md` : références de base et étendues.
- `TriggerFlow_V3/docs/datasheets/` : 49 PDF et `INDEX.md` (correspondance fichier, contenu et BOM).
- `TriggerFlow_V3/baseline_2026-10-29/` : `LISEZ_MOI.md` ; `easyeda_project/` (5 instantanés `.epro`, listés plus bas) ; `fabrication/` (Gerber, BOM, CPL du 29/10, périmés) ; `schematic_pages/` (9 JSON, état de départ du 29/10 : la page FLASH y a encore R90 à R92 et ne contient pas les pull-downs) ; `pcb/` (`pcb_export.json`, `pads_positions_mil.json`, `regles_routage_2026-10-29.json`).
- `TriggerFlow_V3/reference_github_main_ce7fe99/` et `reference_github_v2-wroom_a0f4816/` : copies des branches du dépôt `daniellouvel/TriggerFlow-hard` obtenues par `git fetch` puis `git archive` (la branche locale `master` n'a pas été touchée). `v2-wroom` (commit `a0f4816`, 15/10/2026) est la référence documentaire la plus récente, notamment `docs/bonnes-pratiques-pcb.md` et `docs/pcb-checklist.md`.
- Fichiers préexistants non modifiés : `MCP6S91.pdf`, `RJ456-TH_HX-RJ45-90-5631-1X1-8P8C.pdf`, `XKB Connection PJ-325M.pdf`, `TriggerFlow.bat`, `TriggerFlow.ps1`, dossiers `TriggerFlow/` (anciens fichiers KiCad, obsolètes), `TriggerFlow_V2/`, `Claude outputs/`. Le dossier `TriggerFlow/` montre `TriggerFlow.kicad_pro` et `TriggerFlow.kicad_sch` modifiés dans git : ce n'est pas le fait de cette session.
- Hors dossier projet : fichiers temporaires de l'outil dans `C:\Users\Daniel\AppData\Local\Temp\easyeda-copilot-mcp\responses\` (volatils, ne pas s'y fier) et dans le dossier de travail temporaire de la session (supprimé à la fin de la session).

Instantanés `.epro` (archives zip restaurables par import dans EasyEDA ; une vingtaine de fichiers, dans l'ordre : original, avant_import_pcb, apres_pull-downs, apres_reseau_40N179, apres_nettoyage_segments, avant_import_tantales, apres_tantales, apres_precharge_150, apres_largeur_3V3_MCU, apres_C141_deplace, apres_plan_VISO_IN1, apres_plan_GND_TOP, apres_exclusion_trous, apres_NPTH, apres_NPTH_32, **apres_goulot_12V = le plus récent**) :
- `TriggerFloow_2_2026-10-29.epro` : projet d'origine avant toute modification.
- `TriggerFlow_V3_avant_import_pcb.epro` : copie avec schéma corrigé, PCB d'avant import.
- `TriggerFlow_V3_apres_pull-downs.epro` : après pose et routage des six pull-downs.
- `TriggerFlow_V3_apres_reseau_40N179.epro` : après import du renommage du réseau `$40N118` en `$40N179`.
- `TriggerFlow_V3_apres_nettoyage_segments.epro` : après suppression des segments en trop sur `$40N179` et `FLASH_2`. **C'est le plus récent**, pris le 29/10/2026 à 19:18.

## 6. Modifications effectuées et décisions validées

Dans l'ordre. Projet : `TriggerFlow_V3` (copie). Le projet d'origine `TriggerFloow_2` (`26ca2052009c451a843540557f8f207c`) n'a pas été modifié. [Vérifié]

1. **Copie du projet** par import de la sauvegarde `.epro` comme nouveau projet (identique à l'original : 13 pages, PCB 319 composants, 891 vias, 1918 segments, 21 zones, DRC propre). [Décidé]
2. **Convention de numérotation** : le premier chiffre du désignateur est le numéro de page (page 7 : SHUTTER_FOCUS, page 8 : FLASH). [Décidé]
3. **Page FLASH** : R90, R91, R92 (restes d'une renumérotation automatique) renommées **R810, R811, R812** (valeurs et réseaux inchangés). [Décidé]
4. **Six pull-downs 10 kΩ 0603** (`0603WAF1002T5E`, LCSC C25804, de base) ajoutées au schéma : R813 sur `FLASH_1_CMD`, R814 sur `FLASH_2_CMD`, R815 sur `FLASH_3_CMD`, R816 sur `FLASH_4_CMD` (page FLASH), R77 sur `FOCUS_CMD`, R78 sur `SHUTTER_CMD` (page SHUTTER_FOCUS), chacune de la broche 1 sur la ligne vers un symbole GND, rangées contre la résistance de 180 Ω de la ligne. Réseaux relus identiques, ERC propre. [Décidé]
5. **Mise à jour du PCB depuis le schéma** : appliquée par l'utilisateur dans la fenêtre « Import Changes » d'EasyEDA, **en décochant les lignes de règles de conception** (voir 7). Résultat contrôlé : 325 composants, règles de routage conservées. [Décidé]
6. **Placement et routage des six pull-downs dans le PCB** : faits par l'utilisateur, côté carte (y de 82,9 à 83,4 mm), avec cinq nouvelles vias GND de 0,61/0,305 mm (R78 utilise une via GND existante). DRC à 0 violation. [Décidé]
7. **Réseau interne `$40N118`** : refait par l'utilisateur dans le schéma, devenu `$40N179` (mêmes broches : R86 pin 2, U81 pin 6, U82 pin 3). Import du renommage appliqué (lignes de règles décochées). L'utilisateur a ensuite supprimé le segment en trop du PCB sur ce réseau. [Décidé]
8. **Segment de 0,023 mm sur `FLASH_2`** supprimé par la session après accord ; coude refait en (48,895 ; 108,331 mm) en prolongeant les deux pistes voisines ; le réseau repasse à 8 segments. DRC à 0. [Décidé]
9. **Assemblage** : JLCPCB monte **tous** les composants, y compris les 24 traversants (6 RJ45, 5 jacks, 7 JST XH, 1 JST VH, prise DC, 2 barrettes, B0505S, relais). À confirmer au devis. [Décidé]
10. **Datasheets** : 49 PDF rangés et vérifiés fichier par fichier ; `HCPL-063L.pdf` (qui contenait en fait le TLV3501) renommé `TLV3501_TLV3502_SBOS321D.pdf` ; les quatre PDF ajoutés à la main par l'utilisateur ont été contrôlés et renommés (voir `INDEX.md`). [Vérifié]
11. **Tantales 22 µF** TAJA226K010RNJ (C11366, étendu) : C139 (VISO_3V3), C140 (+3V3), C141 (3V3_MCU, à côté de C105 et C106, déplacé ensuite par l'utilisateur). [Décidé]
12. **B0505S** : précharge R123 et R124 de 220 Ω à 150 Ω (C22808, base). [Décidé]
13. **Largeurs d'alimentation** : 3V3_MCU élargi à 0,50 à 0,60 mm ; +3V3, VISO_3V3, +5V acceptés tels quels (courtes branches vers plans, courant faible). [Décidé]
14. **Barrière GND/VISO** : mesurée par calcul ; corrigée par l'utilisateur (plan VISO_GND couche interne 1 réduit, remplissage GND de la couche haute reculé) : au moins 3,15 mm en couche haute et environ 2,5 mm ailleurs hors B0505S (0,88 mm, empreinte fabricant). [Décidé, fait]
15. **Trous de fixation A (4,0 ; 121,0 mm) et B (101,0 ; 121,0 mm)** : passés en NPTH de 3,2 mm, sans réseau, zones interdites agrandies (A rayon 7,08 mm, B rayon 6,45 mm), vias de suture orphelins supprimés par l'utilisateur ; boîtier plastique ou isolant, vis nylon à noter dans la notice. [Décidé]
16. **Contrôles mécaniques (lecture seule)** : antenne ESP32 sans cuivre dans la zone de 6 mm, marge de l'encoche 1,9 à 2,4 mm (à confirmer par essai Wi-Fi) ; USB-C dépassement estimé 0,5 mm (à confirmer en vue 3D) ; RJ45 dépassement estimé 3,5 mm, numérotation des broches non dessinée sur la fiche (test de continuité au prototype). [Vérifié, estimations]
17. **Budget 12 V** : pire cas absolu environ 6,1 A, usage réaliste environ 3,5 A ; bloc laissé au choix de l'utilisateur (8 A sans limite, 6 A avec limite de vannes configurable dans le firmware) ; fusible 6,3 A inchangé ; goulot fusible vers Q121 de 1,47 à 3,07 mm par l'utilisateur. [Décidé]

Décisions de conception **non** prises : choix des tantales 22 µF, solution pour la charge minimale du B0505S, changement des passifs étendus en pièces de base.

## 7. Erreurs rencontrées et solutions déjà testées

| Problème | Solution retenue ou cause |
|---|---|
| `eda.sch_Netlist.getNetlist()` bloque EasyEDA (délai dépassé, reconnexion, nouvel identifiant d'instance) | Ne plus l'appeler. Lire les nets avec `get_schematic` page par page |
| `get_schematic` renvoie la page que le MCP considère ouverte | Faire `open_document` sur la page voulue, puis `get_schematic`. Au-delà de 8 Kio, la réponse est enregistrée dans un fichier |
| Création d'un composant par `sch_PrimitiveComponent.create(...)` : délai dépassé, rien créé | Utiliser `extract_circuit_on_current_page` |
| `extract_circuit_on_current_page` avec les vrais noms de réseau : « unresolved net ports ... (wire conflict) », rien appliqué | Poser le composant avec des noms de réseau **temporaires uniques** (`PD_...`), puis dans EasyEDA supprimer les ports et symboles temporaires, recréer des ports (`createNetPort`) et symboles GND (`createNetFlag`) avec les vrais noms, et corriger le nom de réseau des fils par `sch_PrimitiveWire.modify` (parfois à répéter une fois) |
| `sch_PrimitiveComponent.modify` refuse les ports et symboles de réseau (réservé aux composants) | Supprimer puis recréer |
| `sch_Drc.check` renvoie `false` juste après une modification | Course : relancer seul, il renvoie `true` si le schéma est propre. La liste détaillée n'est pas accessible par l'API : elle est dans la fenêtre DRC d'EasyEDA |
| `import_pcb_changes` n'a pas de mode simulation et exige une validation manuelle dans la fenêtre d'EasyEDA ; une confirmation sans clic sur le bouton d'application n'applique rien | Relancer la fenêtre et demander à l'utilisateur de cliquer sur le bouton d'application. Le fichier CSV d'info exporté par la fenêtre (UTF-16, séparé par tabulations) est lisible |
| La liste d'import contient aussi la suppression de 5 règles de piste, de 2 classes de réseaux et la remise à « default » de 69 règles de réseau | Décocher ces lignes. Sauvegarde : `regles_routage_2026-10-29.json`. Restauration possible par `pcb_Drc.overwriteCurrentRuleConfiguration`, `overwriteNetRules`, `createNetClass` si le cas se reproduit (méthode non testée) |
| Première via GND de R813 à (39,4 ; 79,3 mm) à moins de 0,1 mm de pistes de bus en couche basse (GPIO_VALVE_2, 3, 4) | Via et piste retirées. Le couloir de bus descend jusqu'à environ y = 80 mm, plus bas que supposé |
| Remplissages de cuivre périmés après une modification : erreurs de distance de 0 mm | Reconstruire les zones (fait par l'utilisateur). Le script d'exemple du MCP : `docs/execution/examples/pcb-refill-and-drc.js` |
| Lecture du schéma : erreur d'interprétation de l'axe y | Dans le schéma EasyEDA, **y croît vers le haut** (vérifié avec les broches de U81) |
| Lecture initiale de J71 comme RJ45 | J71 et J81 à J84 sont des PJ-325M ; `README` et netlist de référence du dépôt sont périmés |
| `execute_js` : le budget est de 60 s ; une boucle sur 13 pages a dépassé le délai | Lots de 4 à 5 pages par appel avec `dmt_EditorControl.openDocument` |
| `rm -f *` après `cd` bloqué par la sécurité de l'outil | Supprimer un fichier par son chemin exact, jamais par un motif |
| Python (MSYS) : chemin `/d/...` introuvable depuis Python Windows | Utiliser `D:/...` dans les scripts Python |
| Sorties binaires de `execute_js` | Retourner un `Uint8Array` : l'outil le sauvegarde en `.bin` (utilisé pour les `.epro`, Gerber, BOM, CPL) |
| `openpyxl` absent | Lire les `.xlsx` avec `zipfile` et des expressions régulières |
| Téléchargements refusés ou introuvables : Broadcom, Nexperia, ST, Mornsun anglais, ST en HTTP | L'utilisateur a fourni les PDF ; les pièces LCSC passent par `https://www.lcsc.com/datasheet/<Cxxxxx>.pdf` (page HTML contenant le vrai lien `datasheet.lcsc.com/datasheet/pdf/<hash>.pdf`) |
| Pièce reçue : variantes différentes de celles de la BOM | `B0505S-1WR3L` (fiche anglaise) et `USBLC6-2SC6Y` (automobile) ne sont pas exactement les pièces de la BOM ; les fiches de la pièce exacte restent `B0505S-1WR3_C7465178.pdf` et `USBLC6-2SC6_C7519.pdf` |
| `execute_js` trop lourd (rastérisation de cuivre dans EasyEDA) : l'extension se déconnecte, `list_easyeda_instances` renvoie vide | Ne pas relancer. Faire rouvrir le projet par l'utilisateur (nouvel identifiant d'instance). Exporter seulement les données (pastilles, pistes, remplissages) et calculer en Python local |
| `execute_js` avec une boucle `break` imbriquée : pistes créées en double | Restaurer le point de reprise par `restore_checkpoint_for_current_page` (identifiant renvoyé par `execute_js`), puis refaire avec un `break` sur la boucle extérieure |
| `lib_Footprint.getDocumentSource` : délai dépassé | Ne pas l'utiliser ; lire les fichiers de perçage du Gerber exporté pour retrouver les trous des empreintes |
| `component_search` par MPN ne trouve pas une pièce LCSC | `eda.lib_Device.search('Cxxxxx')` dans `execute_js` donne `uuid` et `libraryUuid`, à passer en objet `{uuid, libraryUuid}` comme `part_uuid` |
| `extract_circuit_on_current_page` : « wire conflict » avec les vrais noms | Poser avec des réseaux temporaires, puis supprimer les ports temporaires, recréer `createNetPort` et `createNetFlag` avec les vrais noms, refixer les noms de fil par `sch_PrimitiveWire.modify` (parfois à répéter) |
| Instantané du projet | `eda.sys_FileManager.getProjectFile(nom)` renvoyant un `Uint8Array` seul (pas dans un objet) ; copier le `.bin` saisi en `.epro` ; comparer deux instantanés en lisant `TriggerFlow_V3.epru` (lignes `type`, `id`) |
| Changement de pièce d'un composant du schéma (valeur, LCSC) | `sch_PrimitiveComponent.modify(id, {manufacturerId, supplierId, otherProperty})` met à jour la pièce sans toucher aux connexions ; puis `import_pcb_changes` |
| Passer un trou en NPTH | `pcb_PrimitivePad.modify(id, {metallization: false, pad: ['ELLIPSE', d, d]})` avec `d` égal au diamètre du trou, puis reconstruire les zones |

## 8. Points restant à traiter, dans l'ordre de priorité

Source détaillée : `TriggerFlow_V3/todo/CORRECTIONS.md`.

1. **Jacks PJ-325M (J71, J81 à J84)** : pointe = pin 5, bague = pin 3, sleeve = pin 1(6), d'après le plan XKB (30/10/2026) : la pin 5 est le ressort dont le contact de repos (pin 4, à 13,0 mm de l'avant) est le plus profond, donc la pointe ; la pin 3 est la bague (contact de repos pin 2, à 7,4 mm). L'empreinte de la carte respecte les cotes du plan (1-5 : 2,5 mm, 5-3 : 5,6 mm, 1-2 : 6,2 mm, 1-4 : 11,8 mm, rangées espacées de 2,0 mm). Flash = pointe (pin 5), SHUTTER = pointe (pin 5), FOCUS = bague (pin 3). Avec une fiche mono, la bague touche la sleeve : FOCUS serait alors en permanence au niveau de `VISO_GND` (à signaler dans la notice). Contrôle de continuité avec un jack réel conseillé à la réception du prototype. [Déduit du plan, non mesuré]
2. **[Fait le 29/10/2026] Tantales 22 µF** sur les sorties de U103, U122 et U124 (AMS1117) : TAJA226K010RNJ (LCSC C11366, 10 V, boîtier A 3216, **étendu**, stock 422 108), C139 (VISO_3V3), C140 (+3V3), C141 (3V3_MCU). Posés au schéma, importés, placés et routés dans le PCB (pistes de 12 mil à confronter aux largeurs d'alimentation du projet), DRC à 0. À compter parmi les références étendues du devis (39 au lieu de 38). Vérifier la polarité sur le modèle 3D avant commande (pin 1 = +).
3. **[Fait le 29/10/2026] B0505S-1WR3** : précharge abaissée, R123 et R124 de 220 Ω à 150 Ω (C22808, base), soit environ 16,7 mA de précharge et environ 24 mA estimés au total (estimation, non mesuré). Schéma et PCB à jour, DRC à 0. Instantané : `TriggerFlow_V3_apres_precharge_150.epro`. À mesurer sur prototype (tension de sortie à vide).
4. **[Fait le 29/10/2026] Budget du 12 V** : pire cas absolu environ 6,1 A (6 vannes à 0,6 A, servo standard en blocage à 2,5 A sous 6 V, +5V à 1,9 A, relais), usage réaliste environ 3,5 A. Décision du 29/10/2026 : choix du bloc laissé à l'utilisateur (non acheté) ; notice : 12 V 8 A pour un usage sans limite, ou 12 V 6 A minimum avec limite du nombre de vannes ouvertes en même temps ; le firmware prévoira une limite configurable, activable si besoin, et la surveillance du blocage du servo ; fusible 6,3 A inchangé ; goulot du tronc 12 V corrigé (fusible vers Q121 de 1,47 à 3,07 mm). [Hypothèses de calcul : vannes et servo non choisis, valeurs à confirmer avec leurs fiches]
5. **[Important] Consommations réelles** : capteurs (PTC de 0,20 A), vannes (500 mA nominal supposé), servo (3 A en blocage supposé, JST XH limité à 3 A par contact). L'utilisateur doit fournir les chiffres.
6. **[Important] Deux MCP4728 à l'adresse 0x60** : reprogrammation du second par LDAC à prévoir dans le firmware, ou autre solution.
7. **[Important] Mesures PCB** : **distance de cuivre GND/VISO mesurée et corrigée le 29/10/2026** (au moins environ 2,5 mm partout après tes modifications sur les plans VISO_GND couche interne 1 et GND couche haute ; exception B0505S à 0,88 mm, empreinte fabricant ; trous de fixation sans réseau laissés flottants, boîtier plastique, vis isolantes à noter dans la notice ; instantané `TriggerFlow_V3_apres_plan_GND_TOP.epro`). **Reste à faire :** largeurs des pistes d'alimentation : **traité le 29/10/2026**, 3V3_MCU élargi à 0,50 à 0,60 mm, les autres réseaux (+3V3, VISO_3V3, +5V) acceptés tels quels avec justification dans `CORRECTIONS.md` (instantané `TriggerFlow_V3_apres_largeur_3V3_MCU.epro`) ; dépassement de l'USB-C au bord de la carte ; marge latérale de l'antenne (environ 1,7 mm) ; orientation de la broche 1 des RJ45 ; orientation et empreintes des autres pièces (relais, JST, prise DC, module) contre les dessins fabricant.
8. **[Important] TVS SMF24A et 2N7002** : limités à 24 V de synchro ; prévoir un adaptateur Safe-Sync dans la notice.
9. **[Mineur]** Libellé de la pin 2 de D13 (symbole BAT54S) : `K` au lieu de `A` (sans effet électrique). Valeur R133 (3,9 kΩ, C23018) signalée en rupture dans l'ancien README : à vérifier. Passifs étendus remplaçables par des pièces de base (180 Ω, 680 kΩ, 100 pF, 1 µF) seulement si le circuit le permet.
10. **[Mineur] Numéros hors norme** signalés, non modifiés sans accord de l'utilisateur : R20, R30, R40, R50, R60, R70 (entrées 1 à 6), R100 à R104 (VALVES), R110 et J133 (MCU), C134 (Alim).
11. **Documentation** : mettre à jour le README du dépôt GitHub (module nu au lieu du DevKit, un USB-C et un header UART, JST XH au lieu de GX12, brochage du servo) si l'utilisateur le décide.
12. **Avant commande JLCPCB** : appliquer les corrections retenues, ERC et DRC à zéro ; régénérer Gerber, BOM, CPL (par `pcb_ManufactureData.getGerberFile`, `getBomFile`, `getPickAndPlaceFile`, ou par la commande directe depuis EasyEDA) ; relire les Gerber dans un viewer ; passer le DFM et le devis ; vérifier le stock de chacune des 60 lignes de BOM (surtout R133/C23018 et les 24 traversants) ; compter les 38 références étendues ; contrôler rotations et orientation de la broche 1 dans l'aperçu de placement ; vérifier les chutes de bord éventuelles (USB-C près du bord). Après réception : continuité et court-circuit avant la première mise sous tension.
13. **Firmware** (correction du 05/11/2026, voir § 3) : moteur de règles et protocole faits. Restent : Wi-Fi (absent), surveillance du blocage du servo, essais sur la carte V3 (servo, lecture des ID, MCP4728 à 0x61), masquage des interruptions `TLV_OUT` tant que les seuils ne sont pas configurés, test de gigue au banc.
14. **Éléments à contrôler en passant** : segment de longueur nulle éventuel ailleurs dans le PCB (non recherché globalement) ; objet « GND e11 » signalé une fois par le DRC après l'import (il a disparu après reconstruction des zones, cause non identifiée).

## 9. Commandes et résultats

Il n'y a **aucune compilation côté matériel** (la compilation du firmware est décrite dans `CLAUDE.md` à la racine : `firmware/tests/run.sh`, `idf.py -B build_v3`). Les vérifications du matériel se font avec le MCP `easyeda-copilot` et quelques scripts :

- Outils MCP utilisés : `list_easyeda_instances`, `select_easyeda_instance`, `get_current_project_info`, `open_document`, `get_schematic`, `get_current_pcb`, `get_pcb_drc_rules`, `check_pcb_drc`, `extract_circuit_on_current_page`, `import_pcb_changes`, `execute_js`, `list_operations`, `list_checkpoints`, `wait_operation`, `preview_pcb` (rendu peu exploitable : n'affichait que les pastilles).
- API EasyEDA appelée par `execute_js` : `sch_PrimitiveComponent`, `sch_PrimitiveWire`, `sch_Drc.check`, `pcb_PrimitiveComponent`, `pcb_PrimitiveLine`, `pcb_PrimitiveVia`, `pcb_PrimitivePour`, `pcb_Drc` (règles), `sys_FileManager.getProjectFile`, `dmt_Project`, `dmt_EditorControl.openDocument`. Un point de reprise est créé automatiquement avant chaque exécution (`list_checkpoints`).
- Outils locaux : `pdftotext`, PyMuPDF (`fitz`) pour lire et rendre les PDF, `git fetch` et `git archive` pour le dépôt GitHub, Python avec `zipfile` pour les `.xlsx`.

Résultats au dernier contrôle [Vérifié] :
- DRC PCB (`check_pcb_drc`) : `[]` (0 violation).
- ERC schéma (`sch_Drc.check`) : `true` (page FLASH).
- PCB (état de fin de session du 29/10/2026) : 328 composants, 855 vias, 21 zones, 21 remplissages, DRC à 0 ; règles de routage identiques à la sauvegarde (seule entrée de réseau renommée : `$40N179`). Ancien contrôle : 325 composants, 896 vias, 21 zones, 21 remplissages ; règles de routage identiques à la sauvegarde ; aucun composant existant déplacé ni réseau de pastille existante modifié (hors `$40N118` devenu `$40N179`).
- Schéma : 13 pages lues, 325 composants, mêmes désignateurs que le PCB, aucune différence de valeur renseignée.

Rappel : les commandes PlatformIO (`pio test -e native`, `pio run -e esp32s3`) du `CLAUDE.md` concernent le projet **OXY-LD3**, pas TriggerFlow.

## 10. Identifiants utiles (valables au 29/10/2026)

- Projet EasyEDA de travail `TriggerFlow_V3` : `aed24908bc194096b1f061e6a548d16d`. Projet d'origine `TriggerFloow_2` : `26ca2052009c451a843540557f8f207c`. Espace Personal : `fb82adabebc1475a88f2f9084150efd4`.
- PCB `TriggerFlow` : `f3a8ae24b288445a`. Schéma `Schematic1` : `797bf25b71d4c8a1`.
- Pages du schéma : MCU `db0fb77681d0652b`, Servo Relai `d2b0e4737669a4d8`, SHUTTER_FOCUS `f478f96d1695befc`, FLASH `62e7645b7cf9052b`, I2C `fe469a944ba379d2`, VALVES `b6f237b1ac12f65f`, Alim `e5f45e9773a63506`, Entree_1 `f765d249308c1805`, Entree_2 `8460c6a988e1066e`, Entree_3 `b7e9372f502821eb`, Entree_4 `bd943168fb81df1b`, Entree_5 `fdab74634efc8c22`, Entree_6 `425507379dc7a013`.
- Dépôt GitHub : `https://github.com/daniellouvel/TriggerFlow-hard` (branches `main` et `v2-wroom`).
- Fiches de consigne du MCP : `C:\Users\Daniel\AppData\Local\npm-cache\_npx\febb4af10212601b\node_modules\easyeda-copilot-mcp\docs\` (`SKILL.md`, `schematic\circuit-mod.md`, `execution\pcb-refill-and-drc.md`).

## 11. État au 30/10/2026 (commande en préparation)

- Carte à 334 composants (6 SMF9.0A ajoutées pour la fermeture rapide des valves, voir plus bas). U114 remplacé par ADS7828EB/2K5 (C701650) car C701648 en rupture ; schéma et PCB à jour, DRC 0.
- Exports régénérés dans `TriggerFlow_V3/fabrication_2026-10-29_v3/` (Gerber, BOM 61 lignes, CPL 328 lignes). Devis JLCPCB : 61/61 lignes appariées, aucune alerte ; décision : 3 cartes assemblées (composants 221,10 $ hors PCB, frais, ~39 lignes Extended).
- Audit schéma bloc MCU fait : rien à corriger. Points à revoir listés dans `CORRECTIONS.md` (entrée 2026-10-30) : pont IO8, câble croisé J133, sortie HCPL-063L, adresses I2C, audit restant (entrée capteur, flash/caméra, valves, servo/relais, alimentation), aperçu de placement JLCPCB, 25 composants traversants.
- **Fermeture rapide des électrovannes (objectif central : photo de gouttes d'eau)** : FAIT le 30/10/2026 sur la carte. Six TVS SMF9.0A (D141 à D146, MDD C123798) en série avec les SS34 (D91 à D96), clamp du drain vers 24 V. Alimentation des valves déplacée (via + piste 1,2 mm sur la couche du bas). DRC 0, 334 composants, 861 vias, instantané `TriggerFlow_V3_apres_clamp_valves.epro`. Reste à mesurer sur la vraie électrovanne ; pont de soudure sur la TVS = retour à la diode seule. Détail dans `CORRECTIONS.md`.
- **Devis JLCPCB (30/10/2026)** : 3 cartes assemblées, total 361,14 € (PCB 40,51 € ; PCBA 320,63 € dont composants 198,99 €, chargement des bobines 72,23 € pour 52 références CMS, mise en route 23,08 €, pochoir 7,41 €). Aucun frais Extended séparé. Pièces traversantes prises en charge (soudure à la main 3,24 € + assemblage manuel 5,73 €). Délai 5-6 jours inclus (4-5 jours : +44,48 €). Commande non passée ; paiement par l'utilisateur.
- **Reste avant paiement** : relire l'aperçu de placement JLCPCB (sens des diodes/TVS D91-D96, D121, D122, D131, D141-D146 ; tantales C139-C141 ; électrolytiques C121, C125, C135, C137) ; débord réel des RJ45 et de l'USB-C à confirmer sur les plans (la 3D en perspective exagère) ; ERC strict de la page VALVES : 6 avertissements à relire.
- **Mémoire de Claude** : situation enregistrée dans `memory/project_triggerflow_v3_situation_2026-10-30.md`.
- **PROCHAINE SESSION - point de reprise** : produire le tableau des positions des pièces polarisées (broche +, cathode ou broche 1, avec coordonnées sur la carte) à comparer avec l'aperçu 3D de JLCPCB, et indiquer quels gros plans prendre. Périmètre : seulement les composants où une erreur de sens détruit la carte ou la fait mal fonctionner (électrolytiques C121, C125, C135, C137 ; tantales C139-C141 ; diodes et TVS D91-D96, D101, D102, D121, D122, D131, D133, D141-D146 ; BAT54S D13..D63 ; 1N4148WS D12..D62 ; CI : broche 1). Ensuite, relecture de l'aperçu, puis décision de commande.
- **Autres points à reprendre à la prochaine session** : (1) adaptateur Safe-Sync pour anciens flashs (> 24 V de tension de synchro) : décrire/dessiner un montage maison (pile + LED d'optocoupleur fermée par la sortie flash, sortie photo-MOS 200-400 V ou opto-SCR, isolation 2,5-5 kV), chercher des références chez LCSC avec fiches, mesurer le retard du photo-MOS (0,1-1 ms, constant, compensé en firmware) ; limite à écrire dans la notice ; (2) adressage I2C : reprogrammer U113 en 0x61 une fois (voir `CORRECTIONS.md`, fiche MCP4728 5.6.8), I2C logiciel obligatoire.
- **Arrêt de la session du 30/10/2026** : commande JLCPCB non passée ; reprise par le tableau des pièces polarisées (voir « PROCHAINE SESSION »).
- **Polarités contrôlées (30/10/2026, après reprise)** : tableau dans `TriggerFlow_V3/docs/POLARITES.md`, comparé aux gros plans de l'aperçu 3D JLCPCB. Tout est conforme (électrolytiques, tantales, diodes, TVS, BAT54S, MOSFET, circuits intégrés, U101, U102). Non vérifiés en 3D, faible risque : J121, J71-J84, CN111, J133, CN132, relais (contrôlé par réseaux), débord USB-C. Prochaine étape : décision de commande (paiement par l'utilisateur), puis adresse I2C U113.
- **Safe-Sync (30/10/2026)** : adaptateur pour anciens flashs > 24 V, schéma et PCB dessinés dans la carte « Board3 » du projet EasyEDA (PCB3), DRC sans erreur, fiche `TriggerFlow_V3/docs/SAFE_SYNC.md`. À faire : contrôle visuel de la sérigraphie, exports de fabrication, mesure du retard au prototype, borne de sortie limitée à 250 V.
- **Mécanique et boîtier (30/10/2026)** : boîtier imprimé en 3D, paroi 1,5 à 2 mm. Débord USB-C 1,2 à 1,5 mm (plan : 0,6 à 0,9), RJ45 environ 2,6 mm, aucune modification d'empreinte. Détail, jeux de découpe et fixation : `TriggerFlow_V3/docs/MECANIQUE_BOITIER.md`. À faire : dimensions pour le modèle 3D. Jacks J71-J84 : validés par l'utilisateur. Stock des références : à vérifier au moment de la commande (BOM Matching du 31/10/2026 02:01 : 62 lignes appariées, aucun avertissement, source JLCPCB partout, 22 Basic et 40 Extended, composants 222,20 $ ; quantités pour 3 cartes malgré l'en-tête « PCB Assembled Qty : 5 » à contrôler dans la page de commande). Safe-Sync (stock C719755, sérigraphie, exports) : à voir plus tard.
- **Aperçu de placement JLCPCB relu (30/10/2026)** : électrolytiques, tantales, diodes de puissance, diodes des valves et points de broche 1 des circuits intégrés principaux conformes (voir `docs/POLARITES.md`). Reste avant paiement : stock des références du devis, connecteurs non vus (J121, jacks, CN111, J133, CN132), U102 et U121 à relire de près.
- **ERC strict Board1 (30/10/2026)** : 0 erreur, 0 avertissement (fenêtre ERC EasyEDA). Les 6 avertissements de la page VALVES notés plus haut ne se reproduisent plus : point clos.
- **Cartes capteur (30/10/2026) :** trois cartes dédiées dessinées dans EasyEDA, détail dans `TriggerFlow_V3/docs/MODULE_CAPTEUR_EASYEDA.md` : adaptateur pour modules Arduino (PCB6, validée), photo (PCB7, R7 47 kΩ, R1 220 Ω), audio (PCB8, R8 4,7 kΩ, R1 1,5 kΩ). Tableaux de montage `TriggerFlow_V3/docs/TABLEAUX_PCB6_ADAPTATEUR.html`, `TABLEAUX_PCB7_PHOTO.html`, `TABLEAUX_PCB8_AUDIO.html` ; exports dans `fabrication_adaptateur_*`, `fabrication_photo_*`, `fabrication_audio_*`. L'ancienne carte universelle à 8 variantes est archivée dans `TriggerFlow_V3/docs/archive_universel/`. Reste : relire les Gerber, vérifier le stock, valider les codes ID dans le firmware.

## 12. Limites de ce document

- Il ne remplace pas `TriggerFlow_V3/todo/CORRECTIONS.md`, qui contient le journal détaillé.
- Les valeurs de composants viennent de la BOM exportée du 29/10 et des netlists lues ; les caractéristiques électriques viennent des datasheets présentes dans `docs/datasheets` (sauf mention contraire, par exemple Vref du LM2596).
- Rien n'a été validé par un essai matériel : jitter, bruit, échauffement, portée Wi-Fi, comportement des flashs et des vannes restent à mesurer sur prototype.
