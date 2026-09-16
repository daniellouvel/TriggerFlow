# TriggerFlow — firmware (Phases 3 et 4)

Deux modules, tous deux compilables et testables sans aucune dépendance à l'ESP32 ni au GUI ([docs/02-architecture-logicielle.md](../docs/02-architecture-logicielle.md) §2.1) :

- **`engine/`** (Phase 3) — le moteur d'exécution décrit dans [docs/06-moteur-de-blocs.md](../docs/06-moteur-de-blocs.md) : scheduler coopératif à contextes légers, table de descripteurs de blocs, HAL générique.
- **`protocol/`** (Phase 4) — le protocole PC ↔ ESP32-S3 décrit dans [docs/04-protocole-communication.md](../docs/04-protocole-communication.md) : trames binaires, tokenizer JSON, compilateur programme JSON → IR, dispatch de commandes. Détails dans [protocol/README.md](protocol/README.md).

## Structure

```
firmware/
  engine/
    include/     hal.h, block.h, scheduler.h — les interfaces stables
    src/         scheduler.c (ordonnanceur), block_registry.c (catalogue de blocs)
  protocol/
    include/     tf_json.h, tf_framing.h, tf_program_compiler.h, tf_commands.h
    src/         implémentations correspondantes
  hal/
    mock/        implémentation hôte de hal.h, utilisée uniquement par les tests
  tests/         tous les tests, via mock HAL (aucune dépendance ESP-IDF)
```

Il n'y a **pas encore** de portage ESP32-S3 réel (pas de `hal/esp32s3/`) : ce n'est pas encore l'étape de la méthode ([docs/01-architecture-globale.md](../docs/01-architecture-globale.md), Phase 6 seulement, après un test GPIO simple). Le portage viendra remplacer uniquement `hal/mock/` par une implémentation GPTimer/RMT/MCPWM/GPIO — `engine/` et `protocol/` ne devront pas changer, c'est tout le sens de la séparation HAL (voir [docs/07-timing-esp32s3.md](../docs/07-timing-esp32s3.md)).

Note pour la Phase 6 : une installation ESP-IDF **v6.0** existe déjà sur cette machine de dev (`C:\esp\v6.0\esp-idf`, `export.ps1`/`export.bat` présents) — pas besoin de la réinstaller quand ce sera le moment.

**Chaîne d'outils vérifiée de bout en bout le 2026-09-17** : `idf.py build`/`flash`/moniteur série testés réellement (pas juste "devrait marcher") sur cette machine, avec l'exemple `hello_world` d'ESP-IDF flashé sur une carte de test branchée sur COM14 — build réussi, flash réussi, sortie série confirmée ("Hello world!" + infos puce). Ce test utilisait une carte **ESP32-C3** (détectée via `esptool chip-id`), pas la cible finale du projet ; la carte de référence prévue pour ce projet est une **ESP32-S3-DevKitC-1 (WROOM-1-N16R8)**, commandée mais pas encore livrée au moment du test. `export.sh` en Bash échoue à trouver le bon environnement Python sur cette machine — utiliser `export.ps1` en PowerShell.

**Premier vrai run du moteur sur du silicium, même jour** : `firmware/hal/esp32c3_poc/` (HAL **jetable**, à supprimer une fois `hal/esp32s3/` en place) branche `engine/`+`protocol/` (aucune modification à ces deux dossiers) sur de vrais `gpio_set_level`/`esp_timer_get_time` de l'ESP32-C3. Programme "VALVE ON → DELAY 5ms → VALVE OFF" compilé depuis du JSON réel, exécuté 200 fois via le vrai `tf_dispatch_command`, chronométré via les événements du ring buffer (`tf_event_log`) : délai demandé 5000µs, mesuré **5004,08 µs en moyenne, écart-type 0,83 µs** (attente logicielle `esp_rom_delay_us`, pas une alarme GPTimer matérielle — voir [docs/09-strategie-test-timing.md](../docs/09-strategie-test-timing.md) §9.4 pour les réserves complètes). Résultat **indicatif seulement** — mauvaise puce, mauvaise méthode de réveil pour les chiffres définitifs — mais prouve que la chaîne complète JSON → compilateur → scheduler → HAL fonctionne réellement de bout en bout, sans aucune modification du code portable.

Pour une carte de prototypage avec assez de broches exposées pour la liste d'E/S de référence ([docs/03](../docs/03-architecture-materielle.md)), une **ESP32-S3-DevKitC-1** (toutes les broches sorties, documentation Espressif officielle) sera probablement plus confortable que la Super Mini pendant les Phases 8-10 ; la Super Mini convient bien pour les Phases 5/6 (peu de broches nécessaires) et pour un boîtier final compact une fois le PCB dédié conçu (Phase 11).

## Compiler et lancer les tests

Aucun CMake/ESP-IDF nécessaire pour cette étape — un simple `gcc` hôte suffit :

```bash
firmware/tests/run.sh
```

(166 vérifications actuellement, sur 10 fichiers de test — moteur, tokenizer JSON, trames binaires, compilateur programme, dispatch de commandes, blocs conditionnels/boucle, état sûr au STOP, PAUSE/RESUME, GET_INPUTS/SET_OUTPUT/DOWNLOAD_PROGRAM/GET_LOG.)

## Ce qui est couvert

- `engine/scheduler.c` : contextes d'exécution (`ExecContext`), sémantique fan-out (une branche originale + une branche créée par appel de pool par sortie supplémentaire), sémantique de jonction fan-in (`in_edge_count > 1`, ne laisse passer que la dernière arrivée — [docs/08-synchronisation.md](../docs/08-synchronisation.md) §8.3), le principe "armer et laisser faire le matériel" (`EXEC_WAIT_TIMER`/`EXEC_WAIT_INPUT` vs `EXEC_CONTINUE`), le branchement exclusif `EXEC_BRANCH` (IF/COMPARE/AND/OR/NOT/LOOP/COUNTER, décidé le 2026-09-16 : un port choisi, jamais de fan-out vers les autres) et les portes à compteur (`counting_gate`, LOOP/COUNTER : `in_edge_count > 1` sans barrière, chaque arrivée incrémente un compteur par nœud).
- `engine/block_registry.c` : START/END/STOP, DELAY/TIMER/PULSE/TIMEOUT, sorties génériques (DIGITAL_OUTPUT/VALVE/LASER/SOLENOID/STROBE/CAMERA_TRIGGER/PULSE_OUTPUT/FLASH_TRIGGER), entrées génériques (WAIT/PHOTOGATE/DIGITAL_INPUT/INPUT_EDGE/TRIGGER/SENSOR/PIEZO), et **IF/COMPARE/AND/OR/NOT** (lecture directe d'un ou deux canaux, pas de fils porteurs de valeur) et **LOOP/COUNTER** (compteur interne + back-edge, pas de bloc VARIABLE séparé) — trois décisions explicites du 2026-09-16, voir le commentaire en tête de `block_registry.c`.
- `protocol/` : voir [protocol/README.md](protocol/README.md) pour le détail des 4 couches (trames, JSON, compilateur, commandes) et des commandes implémentées.
- `tests/test_linear_sequence.c` et `test_parallel_branches.c` : rejouent les deux exemples gouttes d'eau de la spec à la main (IR construite en C).
- `tests/test_program_compiler.c` et `test_commands.c` : rejouent les **mêmes exemples**, mais compilés depuis du vrai JSON — prouve que le compilateur produit un comportement équivalent à l'IR écrite à la main.
- `tests/test_conditionals.c` : IF/COMPARE/AND/OR/NOT (les deux branches, testées séparément) et LOOP/COUNTER (une vraie boucle à 3 itérations avec back-edge dans le graphe compilé, vérifiée par le nombre d'impulsions émises).
- `engine/tf_event_log.c` : ring buffer d'événements non bloquant (docs/02 §2.3) — écritures de sortie, impulsions, arrivées d'entrée, horodatées, poussées depuis `block_registry.c`/`scheduler.c` indépendamment du backend HAL. Vidé par `GET_LOG`.
- `protocol/tf_commands.c` : en plus des commandes déjà listées, **GET_INPUTS** (état de chaque canal marqué "entrée" par le programme chargé, par nom), **SET_OUTPUT** (mode manuel, refusé pendant une séquence active), **DOWNLOAD_PROGRAM** (JSON exact conservé depuis l'upload), **GET_LOG** (vidage du ring buffer ci-dessus) — décidé et implémenté le 2026-09-17.
- `tests/test_io_and_log.c` : les quatre commandes ci-dessus, y compris la comparaison octet-pour-octet du DOWNLOAD_PROGRAM avec l'upload d'origine et la vérification qu'un second GET_LOG revient vide (vidage réel, pas une relecture).

## Ce qui n'est délibérément pas couvert

- **VARIABLE** et tout bloc à fils porteurs de valeur — nécessiteraient un système de stockage nommé qui reste hors scope tant qu'aucun bloc n'en a réellement besoin (décision du 2026-09-16). Le compilateur rejette explicitement un programme qui en utilise un (`TF_COMPILE_UNKNOWN_BLOCK_TYPE`) plutôt que de deviner un comportement.
- **PWM** — nécessiterait une nouvelle primitive HAL (MCPWM) non ajoutée pour l'instant, rien ne la consomme encore.
- Le portage `hal/esp32s3/` (GPTimer, RMT, MCPWM, GPIO) — Phase 6 de la méthode.
- Tout chiffre de timing réel — ce moteur n'a encore tourné que sur un mock hôte à ticks logiques ; aucune mesure d'oscilloscope n'existe avant la Phase 7 ([docs/09-strategie-test-timing.md](../docs/09-strategie-test-timing.md)).
- **GET_INPUTS/SET_OUTPUT n'ont pas de registre de canaux indépendant d'un programme** : tester une E/S avant tout envoi de programme n'est pas encore possible — voir [protocol/README.md](protocol/README.md).
- Le protocole n'a toujours aucun transport réel branché ni côté firmware ni côté éditeur — pas de matériel avant la Phase 6 (voir la question posée et tranchée le 2026-09-17 : pas de simulation en attendant).
