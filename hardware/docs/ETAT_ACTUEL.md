# TriggerFlow : état actuel (dernière version validée, 04/11/2026)

Ce document remplace l'ancien § 15 « Ouvert / non tranché » de `README.md` (branches `main` et `v2-wroom`, version à DevKit et v2). Il décrit la **carte V3** telle qu'elle est aujourd'hui. En cas de contradiction avec un autre fichier, ce document prime, puis le schéma EasyEDA.

Référence de travail : projet EasyEDA `TriggerFlow_V3`, instantané `projet_easyeda/TriggerFlow_V3_valide_2026-11-04.epro`, étiquette git `carte-v3-validee-2026-11-04` (dans l'ancien dépôt `TriggerFlow-hard`, non reprise ici).

## 1. Où en est le projet

| Élément | Statut |
|---|---|
| Schéma (13 pages, 334 composants) | Terminé. ERC à zéro |
| PCB (175 × 125 mm, 4 couches, 689 vias) | Terminé. DRC à zéro |
| Fichiers de fabrication (Gerber, BOM, CPL) | Générés le 04/11, contrôlés, dans `fabrication/2026-11-04/` |
| Carte jugée prête à commander | Oui, par l'utilisateur |
| Commande JLCPCB | **Passée le 05/11/2026** (tag `carte-v3-commandee-2026-11-05`) |
| Firmware | En cours, dépôt `daniellouvel/TriggerFlow`, branche `refonte-blocs` |
| Tests sur carte réelle | **Aucun** |

Devis JLCPCB du 30/10 : 3 cartes assemblées, 361,14 €. À refaire avant paiement, car la BOM a changé depuis (voir § 5).

## 2. Architecture de la carte V3

- **MCU :** module nu ESP32-S3-WROOM-1-N16R8 (U101), soudé directement. Plus de DevKit, plus de barrettes 1×22.
- **Entrées capteurs :** 6 voies identiques (pages Entree_1 à Entree_6). Chaque voie : protection (PESD5V0S1BB, BAT54S), gain programmable MCP6S91 (SPI), comparateur TLV3501 à seuil par DAC MCP4728.
- **Sorties :** 4 flashs et 1 appareil photo (focus et déclencheur) par optocoupleur HCPL-063L et jacks PJ-325M ; 6 électrovannes 12 V (MOSFET AO3400A, roue libre SS34, TVS SMF9.0A) ; 1 servo (LM2596S-ADJ réglé vers 6 V, coupure par SERVO_OFF) ; 1 relais HF32F/012-ZS3.
- **Alimentation :** prise DC 12 V, fusible 6,3 A, protection d'inversion AO4407A, LM2596S-5.0 (+5V), AMS1117-3.3 (+3V3 et 3V3_MCU), B0505S (VISO isolé pour flashs et caméra).
- **Bus :** I2C (MCP23017 à 0x20, MCP4728 à 0x60 et 0x61, ADS7828 à 0x48), SPI vers les six MCP6S91.
- **Connectique :** RJ45 blindés pour les six capteurs, PJ-325M pour flashs et caméra, JST XH pour vannes et servo, JST VH pour le relais, USB-C, barrette UART.

**Brochage de référence :** `docs/BROCHAGE.md`. C'est la seule source à utiliser pour le firmware.

## 3. Points figés depuis le 04/11

- Pas de 1×22 : le module WROOM est soudé. Le point « barrettes 1×22 » de l'ancien § 15 est supprimé.
- Affectation MCP23017 : CS et PU_EN de chaque entrée sont entrelacés (CS_1 GPB2, PU_EN_1 GPB3, …, CS_4 GPA0, PU_EN_4 GPA1, …). Le firmware l'applique depuis `ef8fb07`.
- Pull-downs 10 kΩ sur les lignes de commande flash, focus et déclencheur.
- Tantales 22 µF TAJA226K010RNJ sur les sorties des AMS1117 (C139, C140, C141).
- Précharge du B0505S : 150 Ω (R123, R124).
- Fermeture rapide des électrovannes : TVS SMF9.0A en série avec les SS34 (D141 à D146).
- Trous de fixation A et B en NPTH de 3,2 mm, sans réseau.
- Repères de positionnement (fiduciales) en trois points.

## 4. Ce qui reste ouvert

### À vérifier à réception

Commande passée le 05/11/2026. Ces points n'ont pas été confirmés avant commande :

- Stock et BOM : R133 (C23018, rupture signalée ; secours 39 kΩ / 10 kΩ, même rapport, tension servo ≈ 6,03 V, à confirmer dans la fiche LM2596) ; diode D101 SS14 (C2480).
- Débord réel de l'USB-C et des RJ45 sur les plans.
- Connecteurs non vus à l'aperçu de placement : J121, jacks, CN111, J133, CN132.
- Reprogrammation physique du MCP4728 (U113) en 0x61 : code firmware prêt, non testé sur carte ; à exécuter à réception.

Mesures et essais : procédure pas à pas dans `docs/TESTS_PROTOTYPE.md`.

- Gain et bande passante du MCP6S91 à ×32 : non vérifiés.
- Tension de sortie du B0505S à vide (charge minimale 20 mA).
- Jitter entrée-sortie avec et sans Wi-Fi (`docs/09-strategie-test-timing.md`, non rempli).
- Essai de l'électrovanne réelle avec la fermeture rapide.
- Continuité des jacks PJ-325M et des RJ45 (numérotation non dessinée sur la fiche RJ45).

### Limites connues à noter dans la notice
- Au-delà de 4 sorties simultanées avec délai < 20 µs, le plancher de `esp_timer` (~20 µs) s'applique.
- TVS SMF24A et 2N7002 limités à 24 V de tension de synchro : adaptateur Safe-Sync pour les anciens flashs (voir `docs/SAFE_SYNC.md`).
- Alimentation 12 V : 8 A sans limite, ou 6 A avec limite du nombre de vannes ouvertes (firmware 0.3.15, à régler à 4 sur la page du téléphone ; testée sur la carte le 30/12/2026 sans vannes, courant non mesuré).

## 5. Points de conception à décider

- **Carte capteur : tranché (04/11/2026), universelle v6 (compacte, ponts regroupés, 30,6 × 33 mm depuis le 04/11/2026), à fabriquer.** Les anciennes cartes séparées Adaptateur, Photo et Audio sont archivées dans `docs/archive_cartes_separees/`.
- **Passifs étendus :** remplaçables par des pièces de base (180 Ω, 680 kΩ, 100 pF, 1 µF) seulement si le circuit le permet. Non décidé.
- **Deux MCP4728 à 0x60 :** code firmware prêt (non testé sur carte). Reprogrammation physique du second (U113) en 0x61 à faire à réception (LDAC sur IO11, I2C logiciel).
- **Boîtier : tranché (04/11/2026), plastique.** Vis nylon. Les trous de fixation sont isolés de la masse.
- **Connectique capteurs : tranché (04/11/2026), RJ45 gardés.** Pas de passage à XH 4 broches ni à barrette 2,54 mm.

## 6. Firmware

- Dépôt : `D:\dev\photo\TriggerFlow`, GitHub `daniellouvel/TriggerFlow`, branche `refonte-blocs`.
- Fait : moteur de règles, protocole USB CDC, lecture des ID, affectation MCP23017 corrigée.
- À faire avant le Wi-Fi :
  - Fonctions d'interruption en IRAM (`GPIO_ISR_IRAM_SAFE`, `GPTIMER_ISR_IRAM_SAFE`).
  - Interruptions installées sur le cœur 1 et non le cœur 0.
  - Suppression du `sdkconfig` local qui masque des options.
  - Test de gigue entrée-sortie au banc.
- MCP4728 : code de reprogrammation du second en 0x61 écrit, non testé ; exécution physique à faire à réception.
- Reste : Wi-Fi (absent), surveillance du blocage du servo (absente), limite du nombre de vannes ouvertes en même temps (budget 12 V ; faite en 0.3.15, testée sans vannes ; reste le courant à mesurer), masquage des `TLV_OUT` tant que les seuils ne sont pas configurés.

## 7. Documents à ignorer

Ces fichiers décrivent des versions anciennes. Ne pas les utiliser pour la carte V3 :
- `README.md` et `BOM-netlist.md` des branches `main` et `v2-wroom` (DevKit, v1, v2).
- `docs/03-architecture-materielle.md` du dépôt firmware, pour les GPIO et l'I2C (le brochage à jour est dans `BROCHAGE.md`).
- Les anciens exports : `baseline_2026-10-29/` et `fabrication_2026-10-31/`, supprimés et récupérables au commit `e4df17d`.

## 8. Historique des versions

| Date | Événement |
|---|---|
| 16/09 | Choix de l'ESP32-S3 DevKitC-1 pour la v1 |
| 15/10 | Branche `v2-wroom` : module WROOM soudé |
| 29/10 | Copie EasyEDA `TriggerFlow_V3` créée à partir de `TriggerFloow_2` |
| 30/10 | Fermeture rapide des électrovannes, devis JLCPCB, polarités contrôlées |
| 04/11 | Gerber et BOM validés, nettoyage des fichiers, fiche de brochage, correction MCP23017 |
| 05/11 | Commande JLCPCB passée (tag `carte-v3-commandee-2026-11-05`) |
