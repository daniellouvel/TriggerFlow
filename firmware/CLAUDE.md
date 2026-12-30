# CLAUDE.md — firmware

Guide pour Claude Code dans `firmware/`. Le contexte projet est dans `../CLAUDE.md`. Le journal des milestones est dans `README.md`, pas ici.

## Rôle

- `engine/` et `protocol/` : code C portable. Aucune dépendance à ESP-IDF ni au GUI.
- `hal/esp32s3/` : HAL réel pour la carte de référence ESP32-S3-DevKitC-1 et la carte V3.
- `hal/mock/` : HAL hôte, utilisé seulement par les tests.
- `hal/esp32c3_poc/` : prototype jetable. Ne pas l'étendre.

## Structure

```
engine/      scheduler, registre de blocs, journal d'événements (include/ + src/)
protocol/    JSON, trames, compilateur programme → IR, commandes (include/ + src/)
hal/mock/    HAL hôte pour les tests
hal/esp32s3/ HAL réel, example_app/ (ESP-IDF), board_v3.*, tools/ (scripts Python)
tests/       suite hôte (run.sh)
tools/       validate.sh, tf_validate.c
```

## Commandes

```bash
firmware/tests/run.sh                        # suite hôte (gcc), doit finir à "0 failed"
firmware/tools/validate.sh prog.json         # compile un programme sans matériel
```

Build ESP32-S3 (ESP-IDF v6.0, `C:\esp\v6.0\esp-idf`, lancer `export.ps1` d'abord) :

```bash
cd firmware/hal/esp32s3/example_app
idf.py set-target esp32s3
idf.py build                  # config devkit
idf.py -B build_v3 build      # config V3 (sdkconfig.board_v3)
```

Flash et moniteur : voir les pièges ci-dessous. Ne pas flasher sans la présence de l'utilisateur.

## Pièges matériels

- **Deux ports USB, deux rôles.** Port UART (puce pont CH343) pour `esptool`/`idf.py flash`. Port USB natif pour le protocole CDC. Le port natif ne passe pas en bootloader seul : si le flash échoue, BOOT maintenu, RESET, puis relâcher BOOT.
- **Un port COM = un seul client.** Fermer l'éditeur PC avant `firmware/hal/esp32s3/tools/hardware_smoke_test.py` ou tout script qui ouvre le port.
- **Brochage** : `hardware/docs/BROCHAGE.md` fait foi. Ne jamais se fier à `docs/03`, aux anciens tableaux du README ou à la mémoire.
- **MCP23017 V3** : CS et PU_EN entrelacés (`EXP_CS_BIT`/`EXP_PU_BIT` dans `board_v3.c`). Ne pas revenir à un calcul `1 << i`.
- **Pins sans GPIO natif** (`GPIO_NUM_NC`, relais et réserve sur le MCP23017) : ne jamais calculer `1ULL << gpio` sans tester `GPIO_NUM_NC` avant. `gpio_config()` renvoie `ESP_ERR_INVALID_ARG` et `ESP_ERROR_CHECK` fait `abort()` au boot. Seul le matériel révèle ce cas.

## Architecture temps réel

- **Core 1** : tâche `tf_engine`, seul propriétaire du scheduler et du graphe. Créée statique, épinglée, priorité `configMAX_PRIORITIES - 1` (2026-12-02). À `- 2`, elle était à égalité avec la tâche Wi-Fi : une tâche réseau qui héritait de cette priorité occupait le cœur 1 sans pouvoir être préemptée. Ne pas la redescendre.
- **Core 0** : tâche TinyUSB / comms `tf_board`. Pile TinyUSB à 8192 octets (`tusb_cfg.task.size`), tâche épinglée Core 0.
- **ISR GPTimer et GPIO** : `IRAM_ATTR`, priorité `ESP_INTR_FLAG_LEVEL3`. Elles postent un événement de 8 octets (type, canal, date du front lue dans l'ISR ; `engine_event_t` dans `main.c`) sur une queue statique de 16 entrées, dont le débordement est compté (`lost.queue` de `GET_STATUS`) (`xQueueSendFromISR`). Seule autre action permise (2026-12-03) : déclencher les sorties préparées par le moteur (`shots_fire_*` dans `hal_esp32s3.c`), par écriture de registres seulement — `rmt_ll_tx_reset_pointer`/`rmt_ll_tx_start` sur une impulsion déjà écrite dans la mémoire RMT, ou `gpio_ll_set_level`. Jamais de moteur, de driver ni d'esp_timer dans une ISR : la fin d'une impulsion de vanne est programmée par `hal_output_claim()` dans la tâche moteur. Une entrée de la table des tirs est soit tirée par l'ISR, soit retirée par le moteur, sous un même spinlock : jamais de double sortie.
- **Chemin moteur en IRAM** (2026-12-02) : `example_app/main/tf_iram.lf` et `CONFIG_FREERTOS_IN_IRAM=y`. Depuis la flash, le moteur attendait le cache quand le Wi-Fi l'occupait : jusqu'à 190 µs de retard au lieu de 50 µs. Une fonction ajoutée au chemin entrée → impulsion doit aussi aller dans ce fichier. Il reste environ 57 Ko de mémoire interne libre en V3.
- **Interdit dans une ISR** : allocation, `ensure_*_configured()`, appel au driver RMT quand le canal est occupé.
- **Verrou** : mutex statique à héritage de priorité autour de chaque accès scheduler/graphe. Le verrou n'est jamais tenu pendant l'écriture USB.
- **Réarmement GPTimer** : après chaque commande, réarmer. Si l'échéance est déjà passée, réavancer le scheduler en boucle. Sinon l'alarme attend le débordement du compteur (~71 min) et le programme semble bloqué.
- `gptimer_register_event_callbacks()` : une seule fois par timer, avant `gptimer_enable()`.
- **Démarrage USB** : un programme envoyé en direct (UPLOAD → START) doit réarmer l'alarme après chaque commande. `usb_transport_hooks_t.after_dispatch` fait ce réarmement ; `usb_transport.c` reste indépendant du scheduler et de la HAL. Sans ce réarmement, le premier DELAY n'a aucune alarme matérielle et le programme reste `RUNNING`.
- **Entrées GPIO** : `hal_esp32s3_register_input_callback(channel, falling, cb, ctx)` câble l'interruption au front demandé (`GPIO_INTR_POSEDGE`/`NEGEDGE` ; aucun filtre anti-parasite n'est configuré sur ces entrées, relevé du code le 4/12/2026). `main.c` l'appelle pour chaque `Graph.channel_is_input` après `UPLOAD_PROGRAM`. `scheduler_on_input_event()` n'a aucune notion de front.
- **TinyUSB** : composant `espressif/esp_tinyusb`, `CONFIG_TINYUSB_CDC_ENABLED=y`. Flush TX avec timeout 0 uniquement : un timeout non nul dans le callback CDC bloque. Tampon TX 4096 (`CONFIG_TINYUSB_CDC_TX_BUFSIZE`) pour qu'une réponse tienne en un appel.

## Règles de sécurité sorties

- Chaque sortie de niveau a un état sûr (`Graph.channel_safe_state`) appliqué au STOP et au RESET.
- Impulsions : sortie momentanée, sauf l'impulsion VALVE longue (`channel_is_pulse`), qui doit être coupable par `hal_pulse_abort()`.
- PWM : oscille en continu, doit être coupable par `hal_pwm_write(…, off)` au STOP. Forcer seulement un niveau GPIO laisserait le MCPWM tourner.
- **Servo** : son alimentation 6 V est pilotée par `SERVO_OFF` (MCP23017 GPA6). Elle suit le PWM : coupée quand le servo est arrêté.
- **Perte du +5 V** : le programme s'arrête. Les vannes, flashs et servo ont perdu leur alimentation.
- Aucun GPIO ne pilote une charge directement (règle racine : GPIO → driver/opto → étage de puissance).
- Impulsion > ~65 ms : train de symboles RMT (un symbole porte 15 bits par niveau). Plafond 10 s (`TF_ESP32S3_PULSE_MAX_TICKS`, choix produit, pas une limite matérielle) ; au-delà, clamp et log d'avertissement.
- **Limite de vannes** (2026-12-30, 0.3.15) : `hal_valve_limit()`, 0 = sans limite (défaut), en NVS (`valves`/`max_open`), réglée par `SET_VALVE_LIMIT`. Règle dans `engine/include/tf_valve_limit.h`, appliquée par le HAL seul. Tout nouveau chemin qui met une broche de vanne à 1 doit passer par `valve_may_open()` sous `s_shot_lock`. Les vannes ouvertes sont lues dans les registres de sortie, jamais dans une copie. Pas de durée maximale d'ouverture (choix de l'utilisateur, 30/12/2026).
- **PAUSE/RESUME** : le temps restant est préservé (décalage des `wait_until_tick`). Une entrée reçue pendant la pause est perdue, pas mise en file.
- Une nouvelle sortie sans état sûr défini ne doit pas être ajoutée.

## Mode tir (2026-12-03)

- Paramètre `shoot_mode` du bloc `START` (`"on"`/`"off"`), lu dans `Graph.shoot_mode` ; autre valeur refusée (`TF_COMPILE_BAD_SHOOT_MODE`). `shoot_max_min` (`Graph.shoot_max_min`, minutes entières 0 à 1440, 5 si absent, 0 = sans limite) : le Wi-Fi revient au bout de ce délai même si le programme tourne encore. Les boutons de la carte sont dans le boîtier : le téléphone est le seul moyen d'arrêter un programme sans fin sans USB. Un bouton BOOT = STOP a été écrit puis retiré le 2026-12-03 pour cette raison. `GET_STATUS` ajoute `"shoot_mode":true` quand le programme chargé le demande.
- Tâche `tf_shoot` (`main.c`, cœur 0, priorité 2, toutes les 50 ms) : coupe le point d'accès Wi-Fi (`hal_wifi_set_off`) quand une séquence en mode tir tourne depuis 500 ms et que la file des prises est vide (`hal_plug_idle`), au plus 2,5 s de plus ; le rallume dès qu'elle est finie ou arrêtée. Le délai laisse partir la réponse au START envoyé depuis la page du téléphone, et la commande « éteindre la lumière » du début.
- Prises en mode tir : pendant la coupure, `plug_task` garde la requête en tête de file sans l'envoyer. Au retour du Wi-Fi, une requête qui échoue est réessayée chaque seconde pendant 30 s (`TF_PLUG_RETRY_MS`), le temps que la prise rejoigne le réseau. Hors de cette fenêtre, une seule tentative, comme avant. Les états d'arrêt de la table `plugs` suivent le même chemin.
- **Non mesuré** : l'effet du mode tir sur la latence et les retards rares. **Testé sur carte V3 (0.3.8, 3/12/2026, relevés `GET_WIFI`/`GET_STATUS` en USB)** : Wi-Fi coupé 0,8 s après le START, revenu à la fin normale et 0,2 s après un STOP ; avec `shoot_max_min` = 1, revenu à 60,2 s, programme toujours en cours, puis arrêté par STOP. Clients reconnectés 4 à 11 s après le retour. **Prise connectée testée sur carte V3 (0.3.9, 3/12/2026, `plug_shoot_test.py`, observée à l'œil)** : une commande donnée pendant la coupure est gardée et acquittée 19,2 s après le retour du Wi-Fi, dès que la prise s'est reconnectée (une autre prise : 5 s) ; fenêtre de reprise de 30 s. Un seul relevé sur la bonne prise. **Non testé sur carte** : les états d'arrêt de la table des prises en mode tir.

## Mise à jour firmware par USB (2026-11-06)

- Table de partitions : `hal/esp32s3/example_app/partitions.csv` (deux slots `ota_0` / `ota_1` de 1,9 Mo). Le module est un N16R8 : `CONFIG_ESPTOOLPY_FLASHSIZE_16MB` est obligatoire, sinon IDF refuse la table (3,9 Mo, supposés 2 Mo).
- Logique portable : `protocol/src/tf_update.c` (CRC-32, base64, déroulé begin/chunk/end). Liaison OTA : `hal/esp32s3/fw_update.c`.
- Rollback : `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`. `fw_update_init()` confirme chaque démarrage ; une image qui ne se confirme pas revient à l'ancienne.
- La première mise en place passe par le port UART (la table change). Ensuite, les mises à jour passent par l'USB.
- Ne jamais déclarer une mise à jour « validée » sans test sur la carte : la suite hôte ne couvre que le protocole, pas l'écriture flash ni le redémarrage.
- Build de la cible : `idf.py -B build_v3 -DIDF_TARGET=esp32s3 build` (le `set-target` seul ne tient pas après `fullclean`).

## Journal GET_LOG

- JSON via `GET_LOG`, pas de trame binaire. Vidage réel : un second appel revient vide.
- Kinds matériels (`start`, `output`, `pulse`, `input`) : seulement pour les blocs qui touchent la HAL.
- Kind `node_exec` (`{"kind":"node_exec","node_index":N}`) : pour tout bloc exécuté, DELAY/IF/LOOP compris. Sert seulement au voyant « exécuté » de l'éditeur.
- L'éditeur relie `node_index` au snapshot `uploadedNodesRef` (dernier `UPLOAD_PROGRAM`/`DOWNLOAD_PROGRAM`), jamais au canevas courant. Ne jamais relier par nom de canal partagé : deux blocs ON/OFF sur le même canal s'allumeraient ensemble.
- `node_exec` est filtré hors du panneau Journal (`LogPanel.tsx`).

## État honnête

Vérifié le 15/11/2026. Écrire ces états tels quels. Ne pas les arrondir.

- **Testé sur carte** (configuration V3 chargée sur le DevKit, 14-15/11/2026) : Wi-Fi du réseau « TriggerFlow », page web (statut, démarrer, pause, reprendre, arrêter), journal `PEEK_LOG`, décalage `SET_TRIM` sur un délai (+500 µs réglés, +465 à +498 µs mesurés sur les horodatages du journal), prises connectées (`SMART_PLUG`, `PING_PLUG`), version `GET_INFO`.
- **Compilé, suite hôte verte (682 vérifications), non testé sur carte** : `GET_OUTPUTS` et `SET_PLUG` (firmware 0.3.1), décalage sur une impulsion de vanne ou de flash, bouton « Appliquer » de la page téléphone.
- **Non testé sur carte V3** : les sorties réelles, sauf l'impulsion de Flash 1 (mesurée à l'analyseur le 2/12/2026), la vanne 1 (mesurée à l'analyseur sur une vraie électrovanne le 3/12/2026) et le relais (commandé et entendu le 3/12/2026) ; la lecture de leur niveau (`GET_OUTPUTS`) n'est pas vérifiée sur le matériel. Les vannes et les flashs sont sur des GPIO natifs (`hardware/docs/BROCHAGE.md`) ; seuls le relais (GPA7) et l'alimentation du servo (GPA6) passent par le MCP23017.
- **Correctif de pause** : un blocage du moteur pendant une pause (watchdog) a été trouvé et corrigé le 14/11/2026, vérifié par pause et reprise sur carte. Pas de test automatique sur l'hôte : le code est dans `hal/esp32s3/example_app/main/main.c`.
- **Mesuré à l'analyseur (2-3/12/2026)** : latence entrée → Flash 1, impulsion de flash, bloc `DELAY`, vanne 1 ; chiffres et limites dans `docs/09-strategie-test-timing.md` §9.4.1. **Non mesuré** : Wi-Fi coupé, les autres sorties, priorités ISR réelles. **Relevé de température (3/12/2026, firmware 0.3.9, sonde interne de la puce, 240 MHz)** : 33,8 °C stable en 20 min au repos et en séquence avec le Wi-Fi actif, environ 24 °C en mode tir ; `docs/09` §9.4.2. Sonde non étalonnée, pas de comparaison à 160 MHz, consommation non mesurée. La Phase 7 n'est pas validée.
- **Mise à jour par USB** : utilisée de nombreuses fois sur la carte V3 le 4/12/2026 (`ota_update.py`, 0.3.11 ↔ 0.3.14, redémarrage et version relue par `GET_INFO`). Le retour arrière sur une image qui ne démarre pas n'a pas été essayé.
- **Manquant** : Wi-Fi sans mot de passe supplémentaire (accès réservé au mot de passe WPA2), GET_LOG non exposé sur la page.

---
## Règles de travail

1. Lancer `firmware/tests/run.sh` après chaque modification de `engine/`, `protocol/` ou `hal/`. Ne pas annoncer « terminé » sans ce résultat.
2. Commits : préfixe `firmware: ` (ex. `firmware: corrige réarmement GPTimer`).
3. Ne jamais écrire « validé sur carte » sans un test matériel réel dans la session. « Compile », « mock vert » et « validé sur carte » sont trois états distincts.
4. Une correction de bug ISR, de pile ou de driver ESP-IDF n'est pas vérifiable par la suite hôte. Le dire explicitement.
5. Ne pas flasher ni ouvrir le port USB natif sans que l'utilisateur soit présent.
6. Toute nouvelle sortie : définir son état sûr et son mode d'arrêt avant de la câbler.
7. `Graph` construit à la main (fixtures de test) : `memset` à zéro avant usage s'il atteint `scheduler_stop_all()`. Sinon les tableaux d'état sûr contiennent de la mémoire pile. `tf_program_compiler.c` n'a pas ce problème.

## Versions (2026-11-06)

- Version du firmware : `TF_FW_VERSION` dans `firmware/protocol/include/tf_version.h`. Renvoyée par `GET_INFO`, affichée dans le menu Aide de l'éditeur.
- Version de l'éditeur : `version` dans `pc-editor/package.json`, injectée au build (`__APP_VERSION__`).
- Les deux versions sont indépendantes (décision de l'utilisateur, 2026-11-07) : chacune ne monte que quand son composant change. Historique : `firmware/CHANGELOG.md` et `pc-editor/CHANGELOG.md` (à mettre à jour dans le même commit que la version).
- Le .bin généré s'appelle `triggerflow_v<maj>_<min>_<patch>_esp32s3_poc.bin` (le nom du projet CMake vient de `tf_version.h`).
