# Changelog — firmware TriggerFlow

Version affichée par `GET_INFO` et dans le menu Aide de l'éditeur : `firmware/protocol/include/tf_version.h` (`TF_FW_VERSION`).
Le .bin généré porte la version dans son nom : `triggerflow_v<maj>_<min>_<patch>_esp32s3_poc.bin`.
Règle : la version firmware évolue indépendamment de la version éditeur (`pc-editor/package.json`) ; chacune monte quand son composant change. Le versionnement commence à 0.2.0 ; l'historique antérieur est dans `git log`.

## 0.3.0 — 2026-11-13

### Ajouté
- Bloc `SMART_PLUG` (« Prise connectée ») : commande une prise Wi-Fi (adresse IP et action on/off). La commande est confiée à la couche HAL sans attente : la séquence ne s'arrête jamais pour la prise, et son temps ne s'ajoute pas au programme. Événement de journal `plug`.
- Erreur de compilation `BAD_PLUG` : adresse absente ou trop longue, ou action autre que on/off.

### Non encore fait
- La carte n'envoie pas encore la commande : `hal_plug_set` est une coquille qui journalise « Wi-Fi not implemented yet ». Le Wi-Fi, le client HTTP et l'enregistrement des identifiants restent à faire.

### Vérification
- Suite hôte : 586 vérifications, 0 échec (nouveau test `test_smart_plug` : la fin de la séquence reste à 1,0 s, les deux commandes sont à leur instant).
- Compilation ESP32-S3 (V3) : réussie.

## 0.2.9 — 2026-11-12

### Corrigé
- Une vanne ou un flash à temps de réponse : la commande dure temps de réponse + impulsion (et non la seule impulsion). Elle part avant l'ouverture, et se termine en même temps que les autres vannes du même DELAY (ex. 50 ms + 100 ms et 100 ms + 100 ms finissent ensemble). L'attente après commande suit la même règle.

### Vérification
- Suite hôte : 570 vérifications, 0 échec (nouveau test `test_pulse_response_time_command`).
- Compilation ESP32-S3 (V3) : à faire après cette version.

## 0.2.8 — 2026-11-12

### Corrigé
- Vannes d'un même DELAY : la compensation s'appliquait seulement si toutes les vannes avaient un temps de réponse. Une vanne sans temps de réponse bloquait tout (les deux vannes partaient à l'heure du bloc). Une sortie sans temps de réponse garde maintenant son heure programmée, et l'autre est avancée.

## 0.2.7 — 2026-11-12

### Corrigé
- Vannes d'un même DELAY : le binaire 0.2.6 flashé ne contenait pas l'attente avant commande. Cette version est celle à flasher pour cette correction (0.2.6.1 demandé, mais le numéro doit avoir trois chiffres).

## 0.2.6 — 2026-11-12

### Ajouté
- Temps de réponse des vannes et des flashs (`latency_us`, écrit par l'éditeur depuis ses bibliothèques) : la commande part avant l'instant programmé, et la suite du programme attend le temps de réponse, pour que l'ouverture tombe à l'heure voulue. Le DELAY qui précède une vanne seule est raccourci d'autant. Sans DELAY devant (START, jonction), la séquence suivante est décalée du temps de réponse. Quand un DELAY alimente plusieurs vannes de temps de réponse différents, il est raccourci du plus grand, et la vanne la plus rapide attend la différence avant sa commande : elles ouvrent ensemble. Nouvelle attente avant commande dans le moteur (`pre_wait_ticks`).

### Vérification
- Suite hôte : 553 vérifications, 0 échec (tests `test_response_time_compensation` et `test_response_time_fanout` : deux vannes de 100 ms et 50 ms ouvrent ensemble à 1,0 s).
- Non flashé ni mesuré sur la carte.

## 0.2.5 — 2026-11-12

### Corrigé
- Impulsions en parallèle décalées : la première impulsion sur une sortie prenait 11 à 21 ms (création du canal RMT pendant l'exécution), et les branches suivantes attendaient. Les canaux d'impulsion sont maintenant préparés à `UPLOAD_PROGRAM`, hors exécution (`hal_pulse_prepare`).
- Journal : une impulsion est horodatée à son départ, et non après l'appel HAL (qui peut bloquer). Le chronogramme montre le vrai début.

### Vérification
- Suite hôte : 535 vérifications, 0 échec (nouveau test `test_pulse_prepare_and_stamp`).
- Compilation ESP32-S3 (config V3) : réussie.
- Non flashé ni mesuré sur la carte : le décalage de 11-21 ms reste à confirmer après flash.

## 0.2.4 — 2026-11-12

### Changé
- `UPLOAD_PROGRAM` est refusé pendant une séquence (en cours ou en pause) : « sequence active, stop it first ». La compilation écrasait les tables d'états sûrs utilisées par la séquence et par STOP.
- `START` pendant une séquence : les sorties repassent d'abord à leur état sûr et les impulsions sont coupées, comme pour un STOP.
- Durée négative ou supérieure à 30 minutes : programme refusé (`TF_COMPILE_BAD_DURATION`). Au-delà d'environ 35 minutes, un délai partait tout de suite. Les durées sont arrondies à la microseconde la plus proche au lieu d'être tronquées.
- Bloc de sortie ou d'entrée sans paramètre `channel` (ou CHRONO sans `channel2`) : programme refusé (`TF_COMPILE_MISSING_CHANNEL`). Il prenait le canal 0.
- Les nombres envoyés en texte (`"count":"3"`, durée, seuil, rapport cyclique, fréquence, valeur) sont lus comme des nombres. Ils valaient 0.

### Ajouté
- Plus de 16 branches en parallèle : `GET_STATUS` arrête la séquence (sorties à l'état sûr), passe en `ERROR` et renvoie `"fault":"branches"` jusqu'au prochain START ou envoi. La branche en trop était abandonnée sans message.
- Journal porté de 64 à 256 événements. `GET_LOG` renvoie `"dropped":N` quand des événements ont été écrasés avant lecture.

### Outillage
- `tools/tf_validate.c` nomme les deux nouveaux refus (`BAD_DURATION`, `MISSING_CHANNEL`).

### Limites
- Le dépassement de branches n'est traité qu'au `GET_STATUS` suivant : sans PC connecté, rien ne l'arrête.
- Pile de la tâche moteur portée de 4 à 8 Ko (`main.c`) : non mesurée sur carte.

### Vérification
- Suite hôte : 529 vérifications, 0 échec (ajout de `test_hardening.c`).
- Build ESP-IDF (config V3, `build_v3`) : compile, `triggerflow_v0_2_4_esp32s3_poc.bin`. Carte : non installé, non testé.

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
