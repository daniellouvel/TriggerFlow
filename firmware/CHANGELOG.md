# Changelog — firmware TriggerFlow

Version affichée par `GET_INFO` et dans le menu Aide de l'éditeur : `firmware/protocol/include/tf_version.h` (`TF_FW_VERSION`).
Le .bin généré porte la version dans son nom : `triggerflow_v<maj>_<min>_<patch>_esp32s3_poc.bin`.
Règle : la version firmware évolue indépendamment de la version éditeur (`pc-editor/package.json`) ; chacune monte quand son composant change. Le versionnement commence à 0.2.0 ; l'historique antérieur est dans `git log`.

Configuration livrée : V3 uniquement (2026-11-14). La même image tourne sur le DevKit ; ses sorties et entrées ne sont alors pas câblées. La configuration DevKit (sdkconfig.defaults seul) reste réservée aux tests de sorties sur le DevKit et n'est pas publiée.

## 0.3.16 — 2026-12-30 (non publiée)

### Corrigé
- **Boucle qui bloquait la carte.** Une `LOOP` sans attente, ou avec un délai plus court que le temps d'exécution de son corps, gardait la tâche moteur et son verrou : un STOP ne pouvait plus passer (sans fin avec 65535 itérations ou des boucles imbriquées). Au-delà de 10 000 blocs exécutés d'affilée sans vraie attente (`TF_BURST_MAX_STEPS`), la séquence est arrêtée, sorties en état sûr, et `GET_STATUS` renvoie `"fault":"loop"`. Une boucle à délai trop court qui allait jusqu'au bout, en retard, peut donc maintenant être arrêtée.
- **Nombre d'itérations.** `LOOP.count` doit être un entier de 0 à 65534 (`TF_COMPILE_BAD_LOOP_COUNT`). Avant, 100000 devenait 34464 sans message.
- **Prise connectée qui figeait le moteur.** `PING_PLUG` et `PLUG_CONFIG` attendaient la réponse de la prise (jusqu'à 2 s par requête) en tenant le verrou du moteur. Ils l'attendent maintenant verrou relâché, et sont refusés pendant une séquence (un STOP aurait sinon attendu la prise).
- **Trop de branches en parallèle.** La séquence est arrêtée par le moteur dès qu'une branche ne peut pas partir. Avant, l'arrêt n'avait lieu qu'au `GET_STATUS` suivant, donc jamais en mode tir sans USB.
- `lost.queue` de `GET_STATUS` ne compte plus que des fronts d'entrée. Les réveils du minuteur refusés par une file pleine y étaient ajoutés, sans rien perdre en réalité : 4982 après l'arrêt d'une boucle folle sur la carte, que l'éditeur annonçait comme des fronts perdus.
- `PAUSE` sur une séquence déjà finie ou arrêtée pour défaut répond `not running`, au lieu de passer la carte en pause.

Suite hôte : `test_self_stop.c`. Script d'essai pour la carte : `tools/self_stop_test.py` (23 vérifications), passé contre le moteur et le HAL simulé, puis sur la carte. Compilé pour l'ESP32-S3 en configuration V3 (ESP-IDF 6.0, TinyUSB pris sur GitHub). **Flashée et testée sur la carte V3 le 30/12/2026, sorties débranchées** : `hardware_smoke_test.py` 15/15 (`test_lost_edges` ignoré, sans générateur), `valve_limit_test.py` 30/30, `self_stop_test.py` 23/23. Réponses à START puis GET_STATUS reçues en 32 ms (boucles sans attente) et 99 ms (délai nul), arrêt de la séquence compris. **Non mesuré** : latence du flash avec ce code. Non essayé : vraie prise connectée, vannes branchées.

## 0.3.15 — 2026-12-30 (non publiée)

### Ajouté
- Limite du nombre d'électrovannes ouvertes en même temps, pour un bloc 12 V de 6 A (décision du 29/10/2026, point F1 de l'audit du 2/11/2026). **Désactivée par défaut** : sans réglage, le comportement est celui de la 0.3.14.
- Réglage `SET_VALVE_LIMIT` (`max`, 0 à 6, 0 = sans limite), gardé par la carte, accessible sur la page du téléphone (« Alimentation 12 V »). C'est un réglage de la carte, pas du programme : il dépend du bloc branché.
- Quand la limite est atteinte (choix de l'utilisateur, 30/12/2026), la vanne en trop reste fermée et la séquence continue aux heures prévues. Le refus est compté dans `GET_STATUS` (`valves_refused`), écrit dans le journal (`valve_refused`) et vaut 0 pour un bloc `Logique`.
- Chemins couverts, tous dans le HAL sous le verrou des tirs : tâche moteur (marche et impulsion), tirs d'interruption (entrée, délai, jonction repliée, reprise après PAUSE), `SET_OUTPUT`, état de sécurité au STOP, PWM sur une vanne.
- Une impulsion à qui il reste 200 µs ou moins ne compte plus, pour que des vannes qui se suivent sans pause ne soient pas refusées. Deux vannes peuvent donc se chevaucher 200 µs au plus en plus de la limite.

### Modifié
- Avec une limite réglée, l'interruption lance d'abord les flashs et les fermetures, puis les ouvertures de vanne.
- STOP éteint d'abord les sorties, puis allume celles dont l'état de sécurité est « Activé ».

### État
- Suite hôte verte (1409 vérifications, `test_valve_limit.c`, interruptions simulées).
- Compile en configuration V3 (ESP-IDF v6.0), compilé hors du PC de développement avec TinyUSB pris sur GitHub : à recompiler sur le PC avant de flasher. Configuration DevKit et `esp32c3_poc` non compilées.
- Script d'essai pour la carte : `tools/valve_limit_test.py` (30 vérifications), passé contre le moteur et le HAL simulé, puis sur la carte.
- **Flashée et testée sur la carte V3 le 30/12/2026, sorties débranchées** : `valve_limit_test.py` 30/30 (limite 4 : quatre vannes ouvertes, deux refusées), `hardware_smoke_test.py` 15/15 (un test ignoré, il demande le générateur d'impulsions). L'utilisateur a confirmé le réglage et les refus affichés sur la page du téléphone, et la limite gardée après une coupure.
- **Non mesuré** : latence du flash avec ce code, courant réel. Pas d'essai avec des électrovannes branchées.
- Pas de durée maximale d'ouverture (choix de l'utilisateur, 30/12/2026).
- Limite connue : deux branches exécutées par la tâche moteur au même instant (sans tir d'interruption) sont traitées dans l'ordre des fils ; si l'ouverture passe avant la fermeture, elle est refusée.

## 0.3.14 — 2026-12-04 (non publiée)

Étape E5 du plan « moteur hybride » : jonctions repliées. Étape E4 (armer toute une chaîne de DELAY à l'avance) abandonnée : elle n'apporte un gain que si un DELAY est plus court que le délai du moteur (~25 à 40 µs), pour un risque de double sortie et une modification du HAL.

### Ajouté
- `arm_joins()` (`scheduler.c`) : après chaque passage du moteur (START, minuteur, entrée, RESUME), une jonction dont **toutes** les branches entrantes sont des attentes de minuteur (ou déjà arrivées) a sa sortie armée pour l'interruption à la date de la dernière branche (barrière) ou de la première (`Convergence`). Le contexte qui franchit la jonction prend le numéro de tir (`Scheduler.join_seq`), si bien que la sortie constate le tir de l'interruption sans le refaire. Rien n'est changé dans le HAL : l'alarme de la dernière branche suffit.
- Reste sur le chemin moteur, comme avant : une branche qui attend une entrée, une branche encore en amont, une attente avec commande préalable ou un nœud d'attente à plusieurs sorties, une jonction qui n'est ni une sortie native ni une `Convergence`.
- Indicateur `scheduler_set_fold_joins()`, éteint par défaut dans le moteur ; allumé par `main.c` sur la carte (`-DTF_FOLD_JOINS=0` pour l'éteindre à la compilation).

Suite hôte verte (1306 vérifications) : `test_join_fold.c` (éteint par défaut, barrière, égalité de dates, `Convergence`, branche sur entrée, PAUSE/RESUME, STOP).

**Flashée sur la carte V3 le 4/12/2026.** Vérifié sur la carte : `GET_INFO` répond 0.3.14 ; `hardware_smoke_test.py` 16/16 (dont `test_merge_join`). Mesuré à l'analyseur 4 MHz, mode tir, `join_bench.py` (Entrée 1 → deux DELAY de 500 et 1000 µs → Flash 1, la jonction est le flash, 1000 fronts à 20 ms) : surcharge par rapport aux 1000 µs, médiane **24,00 µs en 0.3.13** (min 23,50, max 30,00) contre **9,25 µs en 0.3.14** (min 8,50, max 9,75, aucun front au-dessus de 12 µs). 1000 impulsions de flash, de 102,0 à 102,25 µs, sur chaque capture : pas de doublon.
**Mesures complémentaires (4/12/2026, même banc `join_bench.py`, 1000 fronts chacune, même analyseur ; surcharge par rapport à la date de la branche gagnante)** :

| Cas | 0.3.13 (médiane, max) | 0.3.14 (médiane, max) | Impulsions |
|---|---|---|---|
| `Convergence` puis flash, mode tir (500 µs) | 28,00 µs (34,00) | 9,25 µs (9,75) | 1000 / 1000 |
| Jonction = Vanne 1, impulsion 5 ms, mode tir (1000 µs) | 24,50 µs (40,50) | 7,75 µs (8,50) | 1000 / 1000, largeur 5005,0 à 5005,75 µs |
| Jonction = flash, Wi-Fi actif (`--shoot off`, 1000 µs) | 24,00 µs (30,00) | 9,25 µs (10,00) | 1000 / 1000 |

Aucun front au-dessus de 12 µs en 0.3.14 dans aucun cas. Le Wi-Fi n'avait aucun client connecté pendant ces essais.
**Non mesuré** : branches de plus de deux, jonction dans une boucle avec PAUSE, jonction dont la sortie est suivie d'un autre bloc, clients Wi-Fi connectés. L'écart avec les ~6 µs d'un DELAY → flash armé directement (9,25 contre ~6) n'est pas expliqué.

## 0.3.13 — 2026-12-04 (non publiée)

Étape E3 du plan « moteur hybride » : réarmement des sorties au RESUME.

### Modifié
- `scheduler_resume()` arme de nouveau les sorties qui l'étaient avant la PAUSE (attente de DELAY ou d'entrée), à leur échéance décalée. Avant, la PAUSE retirait ces tirs et après la reprise le moteur faisait lui-même les sorties (25 à 38 µs au lieu de ~6 µs mesurés avec les tirs armés). Une attente qui n'avait rien armé n'arme rien.
- Suite hôte verte (1265 vérifications) : `test_resume_rearm.c` (DELAY → flash, entrée → flash, HAL sans tirs) ; `test_isr_shots.c` cas 6 adapté (l'alarme tire après RESUME, le moteur ne double pas l'impulsion).
- La partie « START » de E3 ne demande aucun changement : le premier DELAY ou la première attente après START arme déjà ses sorties dans `scheduler_advance`.

**Flashée sur la carte V3 le 4/12/2026.** Vérifié sur la carte : `GET_INFO` répond 0.3.13 ; `hardware_smoke_test.py` 16/16 (dont `test_pause_resume_preserves_remaining_time`). Latence mesurée à l'analyseur 4 MHz après PAUSE/RESUME (`resume_bench.py` : START → Boucle → Entrée 1 → Flash 1, mode tir, générateur sur Entrée 1, 26 cycles PAUSE/RESUME suivis de deux fronts à 100 ms) : premier front après RESUME médiane 6,00 µs (min 5,50, max 6,50, N = 26), front suivant médiane 6,00 µs (max 6,50, N = 26). Aucun front au-dessus de 12 µs. Le réarmement fonctionne donc sur le matériel pour une entrée → flash.
**Même banc sur la 0.3.12 (mesuré le 4/12/2026, même montage, même capture de 26 cycles)** : premier front après RESUME médiane 24,13 µs (min 23,75, max 24,75, N = 26, tous au-dessus de 12 µs) ; front suivant médiane 6,00 µs (max 6,50, N = 26). Le réarmement de E3 ramène donc le premier front après une reprise de ~24 µs à ~6 µs (entrée → flash, mode tir).
**Non mesuré** : une reprise pendant un DELAY armé sur l'alarme (cas DELAY → sortie) ; un tir en vol au moment de la PAUSE ; les 4 cycles manquants de chaque capture (30 lancés, 26 mesurés sur les deux firmwares : la capture débute avant le banc, cause exacte non vérifiée).

## 0.3.12 — 2026-12-04 (non publiée)

Étapes E0 à E2 du plan « moteur hybride » : fiabilité et observabilité. Le chemin nominal entrée → sortie n'est pas modifié. Suite hôte verte (1243 vérifications).

**Flashée sur la carte V3 le 4/12/2026.** Vérifié sur la carte : `GET_INFO` répond 0.3.12 ; `hardware_smoke_test.py` 15/15 ; `GET_STATUS` renvoie `lost` (tous compteurs à 0) ; `GET_PLAN` sur le scénario à deux gouttes (Entrée → vanne → délai 1 ms → vanne → délai 0,5 ms → Entrée → délai 15 ms → vanne) donne les classes et décalages attendus (2 références EVENT, vannes STATIC à 0, 1000 et 15000 µs de leur référence).
Compteurs de fronts perdus vérifiés avec le générateur de test (DevKit, `TRAIN`/`PULSE` sur GPIO4 vers l'Entrée 1, front montant), programme START → INPUT → VALVE → END : 5 fronts pour une seule attente, `no_waiter` passe à 4 et le programme se termine ; en PAUSE, 3 fronts font passer `paused` à 3, puis un front après RESUME termine le programme sans nouvelle perte. Ce cas est le 16ᵉ scénario de `hardware_smoke_test.py` (`test_lost_edges`, ignoré si le générateur est absent) : 16/16 sur la carte, avec le générateur sur COM17.
**Non validé sur la carte** : la file pleine (`queue`, jamais provoquée), la purge d'un front antérieur au START (`stale`, impossible à provoquer depuis le banc : la file est vidée en quelques µs), et tout effet du placement en IRAM sur le retard d'environ 11 µs par seconde de la vanne. Mesuré à l'analyseur le 4/12/2026 (vanne lancée par le moteur, 1000 fronts à 20 ms, mode tir) : latence entrée → ouverture de la vanne identique en 0.3.11 et 0.3.12 (médiane 25,25 µs) ; le retard périodique n'est apparu dans aucune des deux, l'effet de l'IRAM reste donc indémontré (détails dans `docs/09` §9.4.1).

### Ajouté
- `GET_STATUS` renvoie `"lost":{"paused":N,"no_waiter":N,"stale":N,"queue":N}` : fronts d'entrée reçus pendant une pause, sans attente correspondante, datés d'avant le START du run, et événements que l'ISR n'a pas pu mettre en file (file de 16 pleine). Les trois premiers sont comptés par séquence, `queue` depuis le démarrage.
- `GET_PLAN` : classe de chaque nœud du programme chargé (`static`, `event`, `dynamic`), avec sa référence, son décalage en µs et s'il est armable. Calculé par le compilateur à l'envoi ; le moteur ne le lit pas encore.

### Modifié
- Un front d'entrée daté d'avant le START du run courant est ignoré (et compté) au lieu de satisfaire la première attente : la file du moteur n'est pas vidée par STOP/START.
- `tf_iram.lf` : le reste du chemin d'armement (`hal_output_schedule`, `shots_drop*`, `rmt_build_lead`, …) et le chemin de vanne lancée par le moteur (`soft_pulse`, `ensure_soft_pulse_timer`, `ensure_digital_configured`) passent en IRAM. Ils étaient restés en flash. Effet sur le retard d'environ 11 µs par seconde de la vanne : **non établi** (non reproduit en 0.3.11 le 4/12/2026, voir plus haut).

### Corrigé
- ADC1 (V3) : `hal_esp32s3.c` réutilise l'unité ADC1 déjà prise par `board_v3.c` pour la mesure du +5 V, au lieu d'en demander une seconde (échec du pilote, donc `abort()` par `ESP_ERROR_CHECK`, sur une première lecture analogique d'une entrée 1 à 4). Déduit de la lecture du code, plantage jamais reproduit sur la carte. Vérifié en 0.3.12 sur la carte V3 : un `VARIABLE` en `capture_analog` sur l'Entrée 1 (GPIO4, ADC1) lu trois fois par `GET_INPUTS` renvoie 4095 (entrée à l'état haut, saturée), sans redémarrage. C'était la première lecture analogique depuis le démarrage, donc le chemin corrigé a bien été exercé ; on ne sait pas si la 0.3.11 aurait planté, elle n'a pas été rejouée.

## 0.3.11 — 2026-12-03 (non publiée)

### Modifié
- Entrée → `DELAY` → Flash : le délai est maintenant compté par le RMT du flash. Quand un flash (ou la caméra, ou une sortie impulsion) suit directement un `DELAY` fixe, lui-même juste après une `Entrée`, le canal RMT est préchargé avec « repos pendant le délai, puis l'impulsion », et l'interruption d'entrée le démarre aussitôt : l'attente et l'impulsion sont faites par le matériel, sans l'alarme GPTimer. Visé : délai + le même temps que sans délai (6,25 µs mesurés en 0.3.10, contre délai + 10 µs avec l'alarme). Délai d'environ 3 s au plus (48 mots du bloc RMT) ; au-delà, ou pour une vanne, l'alarme du délai prend le relais comme en 0.3.10. `DELAY_CALC` et un `DELAY` sur une jonction ne sont pas concernés.
- STOP, PAUSE, un nouveau programme ou une branche annulée arrêtent un tel flash pendant son attente ; il n'a pas lieu (après PAUSE, le moteur le refait à la reprise). Un front arrivé au moteur sans que l'interruption ait lancé le flash fait retirer ce tir : le flash part alors sur l'alarme du délai, jamais au front suivant.
- Limite : un réglage fin du délai en direct (`SET_TRIM`) fait après l'armement ne compte qu'à partir du tir suivant.
- Heure du front lue en premier dans l'interruption d'entrée (`hal_esp32s3.c`, `on_gpio_input_isr`), avant de lancer les tirs, et passée au moteur par le rappel d'entrée (`hal_input_event_cb_t` reçoit maintenant `tick`). Trouvé à la mesure : avec un flash à délai armé sur la même entrée, l'heure était lue après son lancement, environ 6 µs trop tard, et une vanne après Entrée → Délai 1 ms s'ouvrait à +14,00 µs au lieu de +8.
- Suite hôte verte (1216 vérifications, 7 nouveaux cas dans `test_isr_shots.c`, interruptions simulées). Image 0.3.11 flashée sur la carte V3 et mesurée à l'analyseur 4 MHz le 3/12/2026, Wi-Fi actif avec 2 clients (détail dans `docs/09` §9.4.1), temps en plus du délai :
  - Entrée 1 → Délai → Flash 1 : +6,00 µs en médiane à 100 µs (max +8,00), +6,25 µs à 1 ms (max +6,75), contre +10,00 µs en 0.3.10 ; avant la correction de l'heure du front : +6,75 µs à 8 ms, +9,75 µs à 50 ms (même écart de +3,5 µs à 50 ms qu'en 0.3.10, sans doute l'horloge de l'analyseur) ;
  - Entrée 1 → Flash 1 sans délai : 6,00 µs en médiane, 6,75 µs au maximum (pas de régression) ;
  - Délai 1 ms → Flash 1 et Vanne 1 en impulsion de 5 ms en parallèle : flash +6,25 µs, ouverture de la vanne +8,00 µs, durée ouverte 5 006,75 à 5 007,00 µs sur 300 ;
  - aucune impulsion en double ni manquante ; largeur du flash 102,00 à 102,25 µs ;
  - Délai 2 s : STOP pendant le délai, aucun flash ; PAUSE 0,5 s puis reprise, un seul flash, 2,502 s après le front ;
  - `hardware_smoke_test.py` : 15/15.
- Mode tir (`START` avec `shoot_mode`, Wi-Fi coupé) mesuré le même jour sur l'image corrigée, mêmes résultats qu'avec le Wi-Fi actif :
  - Entrée 1 → Flash 1 : 6,00 µs en médiane, 6,75 µs au maximum (3 trains, N = 2499), contre 21,25 et 27,00 µs en mode tir 0.3.9 ; la montée à 24-27 µs vue en 0.3.9 ne s'est pas reproduite ;
  - Entrée 1 → Délai 1 ms → Flash 1 : +6,12 µs en médiane, +6,75 µs au maximum ;
  - Délai 1 ms → Flash 1 et Vanne 1 en impulsion de 5 ms : flash +6,00 µs, ouverture de la vanne +8,00 µs, durée ouverte 5 005,00 à 5 005,50 µs (5 007,00 µs avec le Wi-Fi actif) ;
  - Wi-Fi revenu après STOP (2 clients), puis `hardware_smoke_test.py` : 15/15.
- Sorties faites par la tâche moteur, mesurées le même jour (Entrée 1 → `Convergence` → Flash 1 et Vanne 1 en impulsion de 5 ms ; la `Convergence` empêche le tir depuis l'interruption) :
  - Flash 1 : 37,75 µs en médiane en mode tir (p99 49,25, max 84,25), 38,00 µs avec le Wi-Fi actif (p99 54,68, max 83,75), 41,50 µs avec la page web rechargée pendant la capture (p99 85,00, max 101,00 ; 48 % des tirs au-dessus de 45 µs) ;
  - ouverture de Vanne 1 : 25,25 µs en médiane en mode tir et avec le Wi-Fi actif (max 46,50 et 46,75), 29,00 µs avec la page rechargée (p99 67,25, max 82,75) ;
  - le maximum d'environ 84 µs est le premier front du train dans les deux modes (cause supposée : code pas encore en cache, non vérifié) ; en mode tir, un retard d'environ 49,5 µs revient une fois par seconde.
- Ce retard d'une fois par seconde, cherché le même jour en mode tir : il n'apparaît que quand le moteur lance une vanne (la vanne monte environ 11 µs plus tard, 36,25 µs au lieu de 25,25 µs). Avec Flash 1 seul par la `Convergence`, aucun retard à 1, 5, 20 ou 100 ms entre fronts (24,25 µs en médiane, N jusqu'à 20 000). Ce n'est ni la lecture de la température ni le cache. Un essai 0.3.12 qui évitait `esp_timer_stop()` dans `soft_pulse()` ne l'a pas supprimé (toujours +11,5 µs une fois par seconde) et a été annulé. Cause inconnue ; détail dans `docs/09` §9.4.1.
- Entrée 1 → Flash 1 (tir depuis l'interruption) avec la page web rechargée : 6,00 µs en médiane, p99 7,39 µs, mais 3 tirs sur 1023 entre 21,25 et 27,75 µs. Sans rechargement et en mode tir : 6,75 µs au maximum.
- Conclusion : le mode tir reste utile, surtout pour les séquences qui passent par la tâche moteur (après `Si`/`Logique`/`Convergence`, jonctions, fermeture de vanne, relais, PWM, servo).
- Non mesuré : 8 ms et 50 ms après la correction de l'heure du front, flashs 2 à 4, caméra, délai de plus de 3 s (repli sur l'alarme, vérifié par la suite hôte seulement), prise connectée en mode tir avec la 0.3.11.

## 0.3.10 — 2026-12-03

### Modifié
- Sorties lancées depuis l'interruption : les sorties qui suivent une `Entrée` ou un `DELAY` (Flash 1-4, Vannes 1-6 en marche/arrêt ou en impulsion, Caméra, sortie impulsion), en parallèle ou enchaînées sans attente, jusqu'à 8 par attente, sont préparées à l'avance par le moteur et déclenchées par l'interruption qui termine l'attente (front d'entrée ou alarme GPTimer), sans attendre la tâche moteur. Le moteur constate ensuite que c'est fait (`hal_output_schedule`/`hal_output_claim`) et garde la suite de la séquence et le journal ; une sortie non déclenchée par l'interruption est faite par le moteur, comme avant, jamais deux fois. Restent faits par le moteur : relais et sortie réserve (MCP23017), PWM, servo, prises, sorties après un bloc intermédiaire (Si, Logique, Convergence) ou sur une jonction. STOP, PAUSE et un nouveau programme retirent les sorties préparées. Aucun changement dans l'éditeur.
- Suite hôte verte (1167 vérifications, `test_isr_shots.c`, l'interruption y est simulée). Image 0.3.10 flashée sur la carte V3 et mesurée à l'analyseur 4 MHz le 3/12/2026, Wi-Fi actif avec 2 clients (détail dans `docs/09` §9.4.1) :
  - Entrée 1 → Flash 1 : 6,25 µs en médiane, 7,50 µs au maximum (N = 10 000), contre 21,25 µs en 0.3.9 ;
  - Entrée 1 → Délai → Flash 1 : délai + 10,00 µs en médiane (100 µs et 1 ms), + 10,50 µs (8 ms), + 13,50 µs (50 ms), contre + 24 à + 27,5 µs en 0.3.9 ;
  - Vanne 1 en marche/arrêt : ouverture 4,75 µs après l'entrée (28,88 µs en 0.3.6) ;
  - Flash 1 et Vanne 1 en impulsion de 5 ms en parallèle après un délai : les deux partent, aucune impulsion en double ; 2 durées de vanne sur 300 trop longues (5 031,5 et 5 052,25 µs), fermeture encore faite par la tâche moteur ;
  - `hardware_smoke_test.py` : 15/15.
- Non mesuré : flashs 2 à 4, vannes 2 à 6, mode tir avec Wi-Fi coupé.

## 0.3.9 — 2026-12-03

### Ajouté
- Température de la puce : `GET_STATUS` renvoie `"chip_temp_c"` (degrés Celsius, une décimale), dernière lecture de la sonde interne de l'ESP32-S3, relue chaque seconde par la tâche `tf_shoot` (cœur 0, jamais sous le verrou du moteur). Champ absent sans sonde ou avant la première lecture. C'est la température du silicium, pas celle du boîtier, et la sonde n'est pas étalonnée.
- `firmware/hal/esp32s3/tools/thermal_test.py` : relevé de cette température sur une durée donnée (repos, séquence en boucle, mode tir), avec CSV et résumé.
- Suite hôte verte (1108 vérifications). Image 0.3.9 flashée par USB et relevée sur la carte V3 le 3/12/2026 (pièce à 21 °C, 20 min par scénario, un relevé toutes les 10 s) :
  - repos, Wi-Fi actif : 33,8 °C du début à la fin ;
  - séquence en boucle (une impulsion de 100 µs toutes les 100 ms), Wi-Fi actif : 33,8 °C du début à la fin ;
  - même séquence en mode tir (Wi-Fi coupé) : 33,8 °C au début, 24,8 °C après 4 min, 23,8 °C à la fin.
  - Prise connectée en mode tir, vérifiée sur la carte V3 le 3/12/2026 (`firmware/hal/esp32s3/tools/plug_shoot_test.py`, prise à 192.168.4.60, observée à l'œil) : « éteindre » donné au START acquitté à 0,26 s, Wi-Fi coupé à 2,30 s, « allumer » donné à 6 s pendant la coupure et gardé, Wi-Fi revenu à 8,16 s, prise reconnectée à 27,06 s, « allumer » acquitté à 27,31 s ; la prise s'est éteinte au début et rallumée vers 27 s. 2 acquittements, 0 échec. Un premier passage sur un autre appareil (192.168.4.50) avait donné le même déroulé avec une reconnexion en 5 s ; le temps de reconnexion d'une prise varie donc d'au moins 5 à 19 s, et la fenêtre de reprise est de 30 s : une prise qui mettrait plus longtemps perdrait la commande. Un seul relevé sur la bonne prise. **Non testé** : les états d'arrêt de la table des prises en mode tir.
  Détail et limites : `docs/09-strategie-test-timing.md` §9.4.2. Un relevé par scénario, pas de comparaison à 160 MHz, sonde non étalonnée (résolution d'environ 1 °C). Consommation : non mesurée.

## 0.3.8 — 2026-12-03

### Ajouté
- Mode tir : paramètre `shoot_mode` du bloc `START` (`"on"`/`"off"`, absent = `"off"`). La carte coupe son Wi-Fi 500 ms après le début de la séquence, une fois les commandes de prise déjà données envoyées (2,5 s d'attente au plus), et le rallume dès qu'elle est finie ou arrêtée. Une valeur autre que `"on"`/`"off"` est refusée (`TF_COMPILE_BAD_SHOOT_MODE`).
- Prises connectées en mode tir : les commandes données pendant la coupure sont gardées et envoyées au retour du Wi-Fi, avec des reprises chaque seconde pendant 30 s le temps que la prise se reconnecte. Même chose pour les états d'arrêt de la table des prises. `GET_STATUS` signale `"shoot_mode":true` et la page web prévient avant le démarrage.
- Durée maximale de la coupure : paramètre `shoot_max_min` du bloc `START`, en minutes entières de 0 à 1440, 5 si absent, 0 = sans limite. Passé ce délai, le Wi-Fi revient même si le programme tourne encore, pour que le téléphone puisse l'arrêter : les boutons de la carte sont dans le boîtier. `GET_STATUS` renvoie aussi `"shoot_max_min"`.
- Vérifié sur la carte V3 le 3/12/2026 : coupure 0,8 s après le START, retour à la fin, 0,2 s après un STOP, et à 60,2 s avec une durée maximale de 1 min. **Non testé sur carte** : les prises en mode tir. Effet sur la latence **non mesuré**.

## 0.3.7 — 2026-12-03

### Amélioré
- Latence entrée → flash. Mesurée sur la carte V3 en 0.3.6 : 49,17 µs en médiane. La répartition relevée avec une image d'essai instrumentée (compteurs de cycles, 160 MHz) montre un chemin limité par le logiciel : interruption 7,7 µs, passage à la tâche moteur 7,1 µs, verrou 2,8 µs, moteur 7,7 µs, préparation 1,4 µs, `rmt_transmit` 19,8 µs.
  - Processeur à 240 MHz au lieu de 160 MHz (`sdkconfig.defaults`). Consommation non mesurée ; température de la puce relevée en 0.3.9 (voir cette version).
  - Impulsion RMT préchargée (`hal_esp32s3.c`) : une impulsion qui tient dans le bloc mémoire du canal (48 mots, jusqu'à 3 s environ) y est écrite une fois par largeur, et un tir ne fait plus que remettre le pointeur de lecture à zéro et démarrer le canal. Les impulsions plus longues, et le premier tir après un passage par le pilote, utilisent `rmt_transmit` comme avant.
  - Mesuré avec les images d'essai équivalentes, carte V3, Wi-Fi actif, analyseur 12 MHz, une capture chacune : 34,17 µs en médiane à 240 MHz seul (N = 117), 21,42 µs avec l'impulsion préchargée (N = 222, 20,92 à 22,25 µs, écart-type 0,30 µs).
  - Image 0.3.7 de production, flashée et mesurée sur la carte V3 le 3/12/2026 (`GET_INFO` = 0.3.7), Wi-Fi actif avec 2 clients, page web non rechargée (différent des mesures 0.3.6), une capture chacune :
    - entrée → Flash 1, analyseur 12 MHz, 1000 impulsions à 10 ms : 1000 réactions sur 1000, 20,75 à 22,42 µs, médiane 21,25 µs, p99 21,75 µs, écart-type 0,29 µs (0.3.6 : médiane 49,17 µs). Impulsion de 100 µs : 102,17 à 102,33 µs, inchangée.
    - vanne 1 (vraie électrovanne 12 V 2,5 W, sortie GPIO + `esp_timer`, sans RMT), analyseur 4 MHz, 150 impulsions de 5 ms à 50 ms : 150 sur 150, ouverture 21,75 à 38,75 µs après l'entrée, médiane 21,75 µs (0.3.6 : 32,00 µs) ; durée ouverte 5006,25 à 5007,00 µs, médiane 5006,75 µs (0.3.6 : 5009,50 µs). Le gain de la vanne vient des 240 MHz seuls.
  - Vérifié sur la carte V3 le 3/12/2026 (image 0.3.7, analyseur 4 MHz sur Flash 1, journal `GET_LOG` pour les quatre flashs) :
    - STOP 0,50 s après le début d'une impulsion préchargée de 2 s : Flash 1 revient au repos, impulsion mesurée 501,36 ms ;
    - 100 µs, puis 4 s (trop longue pour le bloc, passe par le pilote), puis deux fois 100 µs : 102,25 µs, 4 000 295 µs, 102,25 µs, 102,50 µs. Le pilote ne termine pas son impulsion trop tôt, et le préchargement reprend après lui ;
    - quatre flashs déclenchés en même temps, trois fois : le journal montre les quatre impulsions à chaque fois, Flash 1 mesure 102,25 µs les trois fois. Flashs 2 à 4 non observés à l'analyseur.
- Changement de comportement : un tir sur un flash dont l'impulsion préchargée précédente n'est pas finie la relance (la sortie reste haute, la nouvelle largeur compte à partir du nouveau tir). Avant, le pilote mettait le second tir en file derrière le premier.

### Corrigé
- Impulsion RMT dont la largeur tombe exactement sur une fin de symbole (multiples de 65 534 µs) : la dernière moitié de symbole était remplacée par la queue basse d'un tick, l'impulsion sortait trop courte. Un mot bas séparé est maintenant ajouté. Non observé sur la carte, trouvé à la relecture.

### Mesuré (0.3.6, après sa publication)
- L'image 0.3.6 de production a été flashée et mesurée sur la carte V3 le 2-3/12/2026 : `docs/09-strategie-test-timing.md` §9.4.1 (latence entrée → Flash 1, `DELAY`, vanne 1 sur une vraie électrovanne).

## 0.3.6 — 2026-12-02

### Corrigé
- Réveils tardifs de la tâche moteur, Wi-Fi actif. Le moteur était créé à la priorité `configMAX_PRIORITIES - 2`, la même que la tâche Wi-Fi d'ESP-IDF. Une tâche réseau (`tcpip`, `httpd`, sans cœur attitré) qui détenait une ressource attendue par la tâche Wi-Fi héritait de cette priorité et pouvait occuper le cœur 1 : à priorité égale, le moteur ne la préemptait pas. Le moteur est maintenant à `configMAX_PRIORITIES - 1` (`main.c`), niveau qu'il partage avec la tâche IPC d'ESP-IDF.
- LED d'état : la tâche `tf_led` (priorité 1, cœur 0) prenait le verrou du moteur toutes les 20 ms pour compter les contextes. Interrompue par le Wi-Fi en le tenant, elle a fait attendre le moteur 777 µs (une réaction sur 10 000). Elle lit maintenant un indicateur « séquence en cours » que le moteur met à jour sous son verrou, sans prendre le verrou elle-même.
- GET_STATUS qui arrête une séquence pour débordement de branches demande maintenant la resynchronisation de la carte (alarme, LED), comme STOP.
- Mesures sur la carte V3, images d'essai instrumentées (0.3.5 + relevé dans la tâche moteur et dans l'interruption d'entrée, lu par GET_SENSORS), page web rechargée en continu, 3 clients Wi-Fi, trains de 1000 impulsions à 10 ms, entrée → Flash 1. Seuil : traitement terminé plus de 80 µs après le front. Pas d'analyseur sur ces séries longues : durées relevées par la carte elle-même (GPTimer 1 µs).
  - 0.3.5 : 3 réactions lentes sur 10 000, toutes des réveils tardifs (50, 349, 3677 µs) avec `tcpip` sur le cœur 1 ; puis 4 sur 10 000 : 2 réveils tardifs (138, 123 µs), le verrou tenu par `tf_led` (777 µs) et par `httpd` (38 µs).
  - Avec le correctif de la LED : 2 sur 20 000, deux réveils tardifs (240, 156 µs). Pour le premier, `tcpip` occupait le cœur 1 avec la priorité 23 héritée (18 normalement) et l'interruption n'a pas demandé de changement de tâche.
  - Avec la LED et la priorité 24 : 1 sur 20 000, aucun réveil tardif ; le moteur a attendu 259 µs le verrou tenu par `httpd` (cause non établie, voir ci-dessous).
  - Aucun accès flash ni appel IPC pendant ces séries (relevés par l'essai) : la flash n'est pas en cause.
- Reste connu : la page web (`httpd`) prend encore le verrou du moteur quelques microsecondes pour GET_STATUS et PEEK_LOG ; elle a fait attendre le moteur 259 µs une fois sur 20 000. Non corrigé.
- L'image 0.3.6 elle-même n'a pas été flashée ni mesurée.

### Constaté (générateur de test)
- Un `TRAIN` de plus de 1023 impulsions s'arrête à 1023 sans message (probablement le compteur de répétition du RMT, 10 bits sur l'ESP32-S3). Contourné en enchaînant des trains de 1000. Non corrigé.

## 0.3.5 — 2026-12-02

### Corrigé
- Réactions lentes pendant que la page web est chargée. Le serveur web et la liaison USB exécutaient chaque commande en tenant le verrou du moteur : une entrée arrivée pendant une commande attendait sa fin.
  - Mesuré avec une image d'essai instrumentée (0.3.4 + relevé dans la tâche moteur), page rechargée en continu : 9 réactions sur 1000 au-dessus de 80 µs. Pour 7, la tâche `httpd` tenait le verrou ; le moteur l'a attendu de 79 à 938 µs. Pour les 2 autres (169 et 1409 µs entre le front et le réveil du moteur), personne ne tenait le verrou : cause non identifiée, non traitée ici.
  - Un verrou des commandes fait maintenant passer une commande à la fois (USB, page web, surveillance du +5V) ; le moteur ne le prend jamais. `tf_dispatch_command` prend lui-même le verrou du moteur (`tf_device_t.engine_lock`).
  - GET_STATUS, PEEK_LOG et GET_LOG ne tiennent le verrou du moteur que le temps de copier ce qu'elles lisent ; la réponse est construite après. CONNECT, GET_INFO, GET_WIFI, DOWNLOAD_PROGRAM et GET_TRIMS ne le prennent plus du tout. Les autres commandes le gardent pendant toute leur exécution, comme avant.
  - PEEK_LOG et GET_TRIMS sont maintenant comptées en lecture seule : auparavant, chacune relançait la resynchronisation complète sous le verrou du moteur (toutes les 2 s avec la page ouverte).
  - Mesuré sur la carte V3, image identique à celle-ci au numéro de version près (0.3.4 + correctif), page rechargée en continu, 3 clients Wi-Fi, 1000 impulsions à 10 ms, entrée → Flash 1, une capture (analyseur 12 MHz) :
    - 0.3.4 : 5 réactions au-dessus de 60 µs, maximum 1158 µs ;
    - avec le correctif : 1000 réactions sur 1000, aucune au-dessus de 60 µs ; 47,25 à 59,00 µs, médiane 49,25 µs, écart-type 0,69 µs ; impulsions de 102,08 à 102,17 µs.
    - Les deux réveils tardifs sans cause n'ont pas reparu sur cette capture ; une seule capture ne permet pas de dire qu'ils ont disparu. Le trafic réel de la page pendant la capture n'est pas connu.
  - Image 0.3.5 de production, flashée et mesurée dans les mêmes conditions (`GET_INFO` = 0.3.5, `GET_WIFI` : 3 clients, une capture) : 1000 réactions sur 1000, aucune au-dessus de 60 µs ; 47,00 à 59,50 µs, médiane 49,17 µs, écart-type 0,71 µs ; impulsions de 102,00 à 102,17 µs. Les deux réveils tardifs sans cause n'ont pas reparu (deux captures). Le trafic réel de la page pendant la capture n'est pas connu.

## 0.3.4 — 2026-12-02

### Modifié
- Chemin moteur en mémoire interne (IRAM) : tâche moteur, scheduler, blocs, journal, impulsion RMT, et les appels FreeRTOS qu'il attend (`main/tf_iram.lf`, `CONFIG_FREERTOS_IN_IRAM=y` dans `sdkconfig.defaults`). Exécuté depuis la flash, le moteur attendait chaque fois que l'autre cœur (Wi-Fi, NVS) occupait le cache flash partagé.
  - Mesuré sur la carte V3 avec une image d'essai au contenu identique, Wi-Fi actif, 1000 impulsions à 10 ms, entrée → Flash 1 (une capture par image, analyseur 12 MHz) :
    - 0.3.3 depuis la flash : 200 réactions au-dessus de 60 µs, liées au cycle Wi-Fi de 102,4 ms ; maximum 191,75 µs, écart-type 17,65 µs ;
    - avec le placement en IRAM : aucune au-dessus de 60 µs ; 48,58 à 56,25 µs, médiane 49,17 µs, écart-type 0,45 µs.
    - Le nombre de clients Wi-Fi n'a pas été relevé pendant ces deux captures.
  - Image 0.3.4 de production, flashée et mesurée sur la carte V3 dans les mêmes conditions (`GET_INFO` = 0.3.4, une capture par cas) :
    - Wi-Fi actif sans client (`GET_WIFI` : 0 client) : 1000 réactions sur 1000, aucune au-dessus de 60 µs ; 48,58 à 52,58 µs, médiane 49,17 µs, écart-type 0,31 µs ;
    - Wi-Fi actif avec 3 clients (`GET_WIFI` : 3 clients avant et après la capture) : 1000 réactions sur 1000, aucune au-dessus de 60 µs ; 48,58 à 54,50 µs, médiane 49,17 µs, écart-type 0,34 µs. Le trafic réel de ces clients pendant la capture n'est pas connu.
    - Largeur des impulsions : 102,08 à 102,17 µs dans les deux cas.
  - Coût : environ 24 Ko de mémoire interne (57,6 Ko libres en V3 au lieu d'environ 81 Ko).
  - Seul le chemin d'une impulsion déclenchée par une entrée est couvert : le code resté en flash (autres sorties, messages) peut encore attendre le cache.

## 0.3.3 — 2026-12-02

### Corrigé
- Impulsions Flash (RMT) après une mise sous tension. Le canal RMT était préparé à `UPLOAD_PROGRAM` avant que les voies du programme soient reliées à leurs broches : après un démarrage, rien n'était préparé. La première impulsion émise par le moteur (cœur 1) tentait alors de créer le canal, échouait, et recommençait à chaque impulsion en écrivant un avertissement sur la console série : le moteur restait bloqué 10 à 20 ms à chaque flash, et l'impulsion partait par la méthode de secours (109 à 118 µs mesurés pour 100 µs demandés). Un programme « entrée → flash » en boucle à 10 ms ne réagissait qu'à une impulsion sur deux. Le défaut restait masqué si un programme sans entrée avait émis une impulsion avant (création réussie depuis la tâche USB).
  - Les canaux sont maintenant préparés dans `after_command` (`main.c`), juste après la liaison des voies, sur le cœur 0.
  - `hal_pulse_output` ne crée plus jamais de canal : canal existant, sinon impulsion de secours, sans nouvelle tentative ni message.
  - `FLASH_TEST` prépare son canal lui-même.
  - Vérifié sur la carte V3 juste après un démarrage, Wi-Fi actif : 1000 réactions sur 1000 à 10 ms, impulsions de 102,08 à 102,17 µs, latence entrée → flash médiane 49,83 µs (une capture, analyseur 12 MHz). La raison exacte de l'échec de création sur le cœur 1 n'est pas vérifiée (le message part sur la console série).

### Ajouté
- LED d'état de la carte V3 (LED1, MCP23017 GPB1) : séquence en cours = éteinte, double clignotement au démarrage, code d'erreur du dernier programme refusé (N clignotements), USB connecté = clignotement rapide, repos = battement lent. Logique testée sur l'hôte ; le comportement de la LED n'a pas été observé sur la carte.

## 0.3.2 — 2026-11-18

### Modifié
- Servo : garde-fou dans `hal_pwm_write`. Sur le canal servo, la fréquence est forcée à 50 Hz et le rapport cyclique est ramené entre 3 et 12 % (0,6 à 2,4 ms). Vérifié par la suite hôte, la compilation build_v3, et sur la carte V3 : 1 % ramené à 3 % et 20 % ramené à 12 %, positions identiques aux tests normaux (comparaison à l'œil, sans oscilloscope).

## 0.3.1 — 2026-11-15

### Ajouté
- Commande `GET_OUTPUTS` (lecture seule) : niveau réel des sorties numériques du programme. Ne modifie aucune sortie.
- Commande `SET_PLUG` : allume ou éteint une prise du programme à la main. Refusée pendant une séquence, et seulement pour une adresse de prise du programme.
- Page téléphone : bouton ◐ pour passer en clair ou en sombre. Par défaut, la page suit le réglage du téléphone ; le choix est gardé dans le navigateur.

## 0.3.0 — 2026-11-14

Version actuelle du firmware. Regroupe tout ce qui a été fait depuis la 0.3.0 d'origine (les sections 0.3.1 à 0.3.16 ont été fusionnées ici ; le détail par version reste dans `git log`).

### Ajouté
- Bloc `SMART_PLUG` (« Prise connectée ») : commande une prise Wi-Fi (adresse IP et action on/off). La commande est confiée à la couche HAL sans attente : la séquence ne s'arrête jamais pour la prise, et son temps ne s'ajoute pas au programme. Événement de journal `plug`. Erreur de compilation `BAD_PLUG` si l'adresse est absente ou trop longue, ou si l'action n'est ni on ni off.
- Commande `SET_WIFI` (USB) : nom du réseau (1 à 32 caractères) et mot de passe (8 à 63), avec `ip` et `mask` (défaut 192.168.4.1 / 255.255.255.0). Enregistrés dans la mémoire non volatile (partition `nvs`, espace `wifi`). Jamais renvoyés, jamais dans un programme.
- La carte crée son propre réseau Wi-Fi (point d'accès « TriggerFlow ») : les prises s'y connectent, la séquence fonctionne hors domicile.
- Envoi des commandes aux prises : une tâche sur le cœur des communications envoie `GET http://<adresse>/relay/0?turn=on|off` (délai 2 s). La file est bornée : une commande en trop est perdue, jamais le moteur. Adresse refusée si elle contient autre chose qu'une IP ou un nom.
- Commande `PLUG_CONFIG` : réglages d'une prise (pilote `shelly_gen1`) : voyant Wi-Fi, voyant d'alimentation, état au démarrage. Le chemin HTTP est construit par la carte à partir de valeurs vérifiées.
- Table des prises dans le programme (`plugs`, jusqu'à 4), état au STOP et RESET par prise, commande `PING_PLUG` (lecture seule).
- `GET_WIFI` : nom et adresse du réseau, état en direct (actif, appareils connectés, accusés et échecs des prises). Le mot de passe n'est jamais renvoyé.
- Journal : événements des prises (`node_index`, valeur 1 allumer / 0 éteindre), et échecs de commande (`plug_fail`) gardés dans un tampon de 8 entrées.
- Commande `PEEK_LOG` (lecture seule) : les 20 derniers événements, sans vider le journal (l'éditeur continue de lire `GET_LOG`). La page web affiche ce journal en direct.
- Commande `GET_TRIMS` (lecture seule) : décalage actuel de chaque délai et impulsion. La page l'affiche au chargement.
- Page web de pilotage servie par la carte (`http://192.168.4.1/`) : statut, démarrer, arrêter, pause, reprendre, et décalage des délais et des impulsions de vanne ou de flash (`SET_TRIM`). Liste dans l'ordre de l'écran de l'éditeur, avec le nom et la couleur de chaque bloc. Passe par `POST /api`, qui n'accepte qu'une liste fermée de commandes (`tf_http_command_allowed`, `firmware/protocol/src/tf_http_guard.c`) : upload, mise à jour, Wi-Fi et sorties sont refusés. GET_LOG est exclue (elle vide le journal de l'éditeur).

### Corrigé
- Une séquence terminée seule restait « en cours » tant que personne n'avait demandé `GET_STATUS` : l'envoi, la sortie manuelle et la mise à jour étaient refusés à tort. Chaque vérification recalcule maintenant l'état.
- Au démarrage, la mémoire (NVS), la pile réseau et la boucle d'événements sont initialisées avant la lecture des identifiants Wi-Fi. Sans cela le Wi-Fi ne démarrait jamais.
- Un programme refusé à la compilation renvoyait une réponse JSON invalide (guillemets non échappés) : l'éditeur affichait « Échec de la communication ».
- Une pause pouvait bloquer la carte : pendant une pause, le moteur ne consomme pas les échéances, l'alarme restait « à traiter » et la tâche du moteur tournait sans fin (watchdog, plus de réponse USB ni Wi-Fi). Pas d'alarme armée pendant une pause ; la reprise la réarme.
- Build V3 : `sdkconfig.board_v3` doit être combiné avec `sdkconfig.defaults` (`-DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.board_v3"`). Avec la seule configuration DevKit, la carte démarre un programme de démonstration à chaque mise sous tension.

### Modifié
- Arrêter sur la page ne demande plus de confirmation. Démarrer se fait en deux appuis : le bouton devient « Confirmer ? » pendant 3 s.
- Page : nom du bloc tel qu'il est dans l'éditeur (`ui.label`), sans nom « Délai n° » ou « Impulsion EV/flash » ; couleur du bloc en barre et en bordure ; texte d'information en pied de page ; statut à droite du titre ; boutons et lignes plus compacts.

### Vérifié
- Suite hôte `firmware/tests/run.sh` : 657 vérifications, 0 échec (dont le filtre de la page).
- Sur carte (V3) : Wi-Fi et page depuis un téléphone, démarrage depuis la page, pause et reprise, fin de programme, décalage réglé puis remis à 0, bouton « Appliquer » du téléphone. Relevé de temps : un décalage de +500 µs donne +465 à +498 µs sur les horodatages.
- Prises : la prise 192.168.4.50 a répondu après avoir été alimentée (non acquittée auparavant).

### Non vérifié
- Effet réel d'un décalage sur une impulsion de vanne ou de flash (seul un délai a été mesuré).
- Démarrage et arrêt depuis la page pendant une séquence avec prises.
- Mise en page finale : la version avec le texte en pied de page et le statut à droite n'est pas encore flashée au moment de cette version.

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
