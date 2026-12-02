# Générateur de signaux de test (carte DevKit)

Programme de banc pour caractériser le timing de la carte V3 (docs/09 §9.2). Il tourne sur une **ESP32-S3-DevKitC-1**, jamais sur la carte V3, et produit des signaux de référence que l'analyseur LHT00SU1 mesure.

- Code : `firmware/hal/esp32s3/test_generator/` (`tg_core.c` pur C, `tg_app.c` ESP-IDF).
- Activation : `CONFIG_TF_TEST_GENERATOR=y` (menu *TriggerFlow*, désactivé par défaut). Avec cette option, l'application TriggerFlow de production n'est pas compilée.
- Tests hôte : `firmware/tests/test_test_generator.c`, lancés par `firmware/tests/run.sh`.

## 1. Câblage

Niveaux **3,3 V uniquement**. Aucune broche de la DevKit ne doit recevoir 5 V.

Broche de sortie par défaut : **GPIO4**. Elle correspond au canal 0 de la carte.

Deux cas :

- **Vers une entrée de la carte V3** : sortie GPIO4 de la DevKit → entrée capteur de la V3 (par exemple `TLV_OUT_1`, GPIO4 de la V3, après le comparateur TLV3501). Attention : l'entrée V3 passe par le comparateur, qui n'est pas un suiveur logique propre. Le signal de référence mesure donc la chaîne entrée + comparateur + firmware, ce qu'on veut pour le timing de bout en bout.
- **Vers la carte universelle** : GPIO4 → résistance série 1 kΩ → entrée de l'analyseur LHT00SU1 ; masse commune DevKit / analyseur obligatoire.

Masse commune dans tous les cas. Ne jamais alimenter une charge depuis la broche.

## 2. Compilation et flash

Depuis un terminal ESP-IDF (`C:\esp\v6.0\esp-idf\export.ps1`) :

```powershell
cd firmware\hal\esp32s3\example_app
idf.py -B build_tg -D SDKCONFIG=build_tg\sdkconfig -D IDF_TARGET=esp32s3 -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;<fichier contenant CONFIG_TF_TEST_GENERATOR=y>" build
idf.py -B build_tg -D SDKCONFIG=build_tg\sdkconfig flash monitor
```

Le port UART (CH343) sert à `flash` et à la console. Le port USB natif n'est pas utilisé. Ce build ne touche pas le `sdkconfig` versionné.

## 3. Commandes

Console UART0, **115200 bauds**, une commande par ligne. Réponse : une ligne, `OK ...` ou `ERR <raison>`.

| Commande | Effet |
|---|---|
| `SQUARE <freq_hz> <gpio>` | Créneau 50 % continu. Ex. `SQUARE 10000 4`. |
| `PULSE <largeur_us> <gpio>` | Une impulsion active de la largeur donnée, puis repos. Ex. `PULSE 100 4`. |
| `TRAIN <largeur_us> <periode_us> <nombre> <gpio>` | `nombre` impulsions espacées de `periode_us`. Ex. `TRAIN 100 10000 50 4`. |
| `STOP` | Arrête le signal après la fin de l'impulsion en cours, puis la broche reste au repos. Peut mettre jusqu'à une période (10 s au plus) à répondre. |
| `STATUS` | Mode, broche, niveau de repos, paramètres, fréquence effective. |

Commandes insensibles à la casse. Les lignes vides sont ignorées.

### Bornes

| Paramètre | Plage |
|---|---|
| `freq_hz` | 1 à 500 000 (demi-période ≥ 1 µs) |
| `largeur_us`, `periode_us` | 1 à 10 000 000 (10 s) |
| `periode_us` | strictement supérieure à `largeur_us` |
| `nombre` | 1 à 1 000 000 |
| `gpio` | voir §4 |

Une période égale à la largeur donnerait un niveau constant, sans impulsion : refusée avec `ERR period_not_above_width`.

**Motifs répétés** (`SQUARE`, `TRAIN`) : une période entière doit tenir dans la mémoire du canal RMT (95 symboles de 3,2767 ms au plus chacun). En pratique : `SQUARE` à partir de **2 Hz**, `TRAIN` de période jusqu'à environ **0,6 s** (largeur comprise). Au-delà : `ERR pattern_too_long`, et le motif en cours continue. `PULSE` n'a pas cette limite (10 s). Pour une seule impulsion longue, utiliser `PULSE`, pas `TRAIN ... 1`.

### Raisons d'erreur

`unknown_command`, `syntax` (mauvais nombre d'arguments), `bad_number` (non entier positif), `pin_range`, `pin_forbidden`, `freq_range`, `width_range`, `period_range`, `period_not_above_width`, `count_range`, `pattern_too_long`, `rmt_unavailable`, `line_too_long`.

### Exemple de session

```
> SQUARE 100000 4
OK
> STATUS
OK mode=SQUARE pin=4 idle=1 freq_hz=100000 eff_hz=100000.000
> PULSE 100 4
OK
> SQUARE 1000 0
ERR pin_forbidden
> STOP
OK
```

## 4. Broches

Le DevKit expose plus de broches que ce qu'il est sûr d'utiliser en sortie :

| Refusées | Raison |
|---|---|
| 0, 3, 45, 46 | straps de démarrage |
| 19, 20 | USB natif |
| 26 à 32 | flash interne du module |
| 33 à 37 | PSRAM octale (N16R8) |
| 43, 44 | UART0, console série |
| 22 à 25 | absentes sur l'ESP32-S3 |

Les refus de 26 à 32, 33 à 37 et 43-44 vont au-delà de la liste demandée, pour des raisons matérielles. À confirmer sur votre module si vous voulez les libérer.

## 5. Fonctionnement

- Génération **matérielle** par le périphérique RMT en TX, résolution **10 MHz** (100 ns). Pas de `esp_timer` ni de `delay` logiciel.
- Un seul canal RMT, ouvert au démarrage sur la broche par défaut et jamais recréé : le recréer mettait la broche à 0 pendant 116 à 145 µs avant chaque motif. Une commande sur une autre broche déplace le canal (`rmt_tx_switch_gpio`) ; l'ancienne broche reste au repos, pilotée par le GPIO.
- `STOP`, ou une nouvelle commande pendant un motif, ne coupe jamais une impulsion : le motif finit sa période en cours (impulsion puis repos), puis s'arrête. Pour `SQUARE` et `TRAIN`, cela passe par le registre de boucle du RMT (en-têtes privés d'ESP-IDF `esp_private/rmt.h` et `hal/rmt_ll.h`, à revérifier à chaque mise à jour d'ESP-IDF). La nouvelle commande part environ 20 ms après la fin de cette période.
- Broches au repos dès le démarrage : la liste `CONFIG_TF_TG_BOOT_PINS` (menu *TriggerFlow*, par défaut `4,5`) passe en sortie au niveau de repos au début de `app_main`, avant toute commande. N'y mettre que des broches reliées au banc : elles sont pilotées en push-pull. Une liste invalide est ignorée en entier, avec `TG warn boot_pins <raison>` à la console. Mesuré sur GPIO4 et GPIO5 : repos environ 299 ms après le reset. Entre le reset et ce moment (chargeur de démarrage), les broches ne sont pas pilotées et l'analyseur les lit à 0 ; seul un tirage matériel changerait cela.
- Une broche hors de cette liste n'est pas pilotée tant qu'aucune commande ne la vise : son niveau est indéfini jusque-là. Elle passe au repos environ 107 µs avant sa première impulsion (mesuré sur GPIO5 avant l'ajout de la liste).
- Au démarrage, l'ouverture du canal RMT sur la broche par défaut donne un bas d'environ 140 µs, avant toute commande (141 µs mesuré, 0,7 ms après la mise au repos).
- Repos : **niveau haut** par défaut (`CONFIG_TF_TG_IDLE_HIGH`). Les impulsions sont générées à l'opposé du repos.
- Sortie **push-pull** seulement. Le driver RMT d'ESP-IDF 6 ne propose pas de drain ouvert ; le choix « drain ouvert » du cahier des charges n'est donc pas implémenté.
- Une tâche unique, épinglée sur le cœur 1. Pas d'interruption utilisateur.

## 6. Procédure de calibrage

Le calibrage mesure l'erreur propre du générateur, à soustraire ensuite des mesures de la carte V3. Résultats et conditions : `docs/test_generator_calibration.md`.

1. Flasher le build avec `CONFIG_TF_TEST_GENERATOR=y`.
2. Relier GPIO4 à l'analyseur LHT00SU1 (voir §1), masse commune.
3. Analyseur à **12 MHz** minimum (PulseView, export `.sr`). Noter la fréquence de l'analyseur réellement utilisée.
4. Lancer dans l'ordre : `SQUARE 1000 4`, `SQUARE 10000 4`, `SQUARE 100000 4`, `PULSE 100 4`. Pour chaque, capturer au moins 1000 fronts.
5. Mesurer avec `firmware/hal/esp32s3/tools/analyse_sr.py` : `periode` pour les créneaux, `largeur` pour l'impulsion.
6. Reporter moyenne, écart-type et pic-à-pic dans `docs/test_generator_calibration.md`, avec les conditions de test.

## 7. Limites connues

- Le pilotage RMT et la console UART ne sont **pas testés sur l'hôte** : seule la logique pure (parseur, bornes, motif, symboles) l'est.
- `STOP` et le changement de broche sont vérifiés à l'analyseur (2026-12-02, une capture par cas, voir `docs/test_generator_calibration.md`), y compris à 500 kHz et pendant une impulsion de 3 s.
- La limite des motifs répétés (§3) vient du driver ESP-IDF : il tronque un motif trop long avec un simple message, sans erreur. Le générateur la recalcule lui-même (`tg_check_loop_fit`) ; à revérifier si `mem_block_symbols` ou la version d'ESP-IDF change.
- La console lit caractère par caractère sur l'UART0 par défaut (pas `fgets` : il rendait des lignes partielles). Testée sur la DevKit le 2026-12-02 : commandes rapides (60 ms d'écart), commande coupée en trois paquets, 25 s d'inactivité sans watchdog.
- Le défaut « ERR line_too_long » intermittent du premier essai n'a pas été reproduit après correction, mais sa cause exacte n'est pas démontrée : c'est une hypothèse (lecture partielle de `fgets`).
