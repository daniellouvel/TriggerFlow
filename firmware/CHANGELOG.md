# Changelog — firmware TriggerFlow

Version affichée par `GET_INFO` et dans le menu Aide de l'éditeur : `firmware/protocol/include/tf_version.h` (`TF_FW_VERSION`).
Le .bin généré porte la version dans son nom : `triggerflow_v<maj>_<min>_<patch>_esp32s3_poc.bin`.
Règle : la version firmware évolue indépendamment de la version éditeur (`pc-editor/package.json`) ; chacune monte quand son composant change. Le versionnement commence à 0.2.0 ; l'historique antérieur est dans `git log`.

## 0.2.3 — 2026-11-12

### Corrigé
- Bloc d'attente sans bloc après lui (DELAY, INPUT, impulsion avec `pulseWait`) : la branche se termine à la fin de l'attente. Avant, le moteur lisait un nœud inexistant et plantait.
- LOOP imbriquée dans une autre : son compteur repart de zéro quand elle sort par « done ». Avant, son corps ne tournait qu'au premier tour de la boucle extérieure.
- MERGE dans une LOOP : une branche annulée compte comme arrivée, le bloc se réarme au tour suivant. Avant, la branche lente passait à partir du deuxième tour.
- LOGIC dans une LOOP : le bloc se réarme quand toutes ses branches sont arrivées ou annulées, et ne lit plus ses opérandes comme « prêts » depuis le tour précédent. Avant, il se déclenchait au premier tour puis arrêtait la séquence.

### Limite connue
- Si une branche d'un MERGE ou d'un LOGIC n'arrive jamais et n'est pas annulable (attente placée plus d'un bloc en amont), le bloc ne se réarme pas au tour suivant.

### Outillage
- `tools/simulate.sh` : `tf_update.c` ajouté à la compilation (le script ne se liait plus depuis la mise à jour par USB).

### Vérification
- Suite hôte : 490 vérifications, 0 échec (ajout de `test_loop_reentry.c`, 5 cas).
- Build ESP-IDF : non refait. Carte : non testé.

## 0.2.2 — 2026-11-07

### Ajouté
- SET_TRIM (prise de vue) accepte les sorties en impulsion (VALVE, DIGITAL_OUTPUT, FLASH_TRIGGER, CAMERA_TRIGGER en mode impulsion) : la correction allonge ou raccourcit la durée de l'impulsion, comme pour un délai. Une sortie ne peut pas partir plus tôt que son arrivée : seule la durée est réglée.

### Outillage
- `hardware_smoke_test.py` : scénario `test_pulse_trim` (SET_TRIM sur une impulsion pendant un délai, 200 ms + 300 ms = 500000 µs). Aucun changement de firmware.

### Vérification
- Suite hôte : 470 vérifications, 0 échec (test ajouté : une correction allonge l'impulsion).
- Carte (DevKit ESP32-S3, mise à jour USB, GET_INFO 0.2.2) : `hardware_smoke_test.py` 15/15, dont `test_pulse_trim`.
- Mesure électrique de la largeur d'impulsion : non faite (Phase 7, oscilloscope).

## 0.2.1 — 2026-11-06

### Retiré
- Bloc `PHOTOGATE`. Remplacé par `INPUT` (type « Photogate » dans l'éditeur), même exécuteur, mêmes broches. Un ancien programme qui le nomme est rejeté (`TF_COMPILE_UNKNOWN_BLOCK_TYPE`).

### Changé
- Le nom du .bin porte la version (CMake lit `tf_version.h`).

### Vérification
- Suite hôte : 467 vérifications, 0 échec.
- Build ESP-IDF (config V3) : compile. Pas encore installé sur la carte.

## 0.2.0 — 2026-11-06

### Ajouté
- Mise à jour du firmware par USB : `UPDATE_BEGIN` / `UPDATE_CHUNK` / `UPDATE_END`, CRC-32, base64 (docs/04 §4.8).
- Deux partitions applicatives `ota_0` / `ota_1` et rollback si l'image neuve ne se confirme pas au démarrage. Table de partitions à 16 Mo.
- `GET_INFO` renvoie `firmware_version`.
- `GET_STATUS` renvoie `waiting_input` : une séquence attend une entrée.
- `pulseWait` : une sortie impulsion peut attendre la fin de son impulsion avant de continuer.

### Corrigé
- Fan-out après un `DELAY` ou un bloc d'entrée : toutes les branches partent au réveil, pas seulement la première.
- Boucle de reboot sur la carte V3 : les pins sans GPIO natif (`GPIO_NUM_NC`) sont ignorés au démarrage.

### Validé
- Mise à jour USB testée sur le DevKit ESP32-S3 (partition `ota_1` active, suite de test matérielle verte après la mise à jour).
- Carte V3 : pas testée sur silicium.
