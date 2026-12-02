# Calibrage du générateur de signaux de test

**État : partiel.** Mesures faites sur banc (DevKit, GPIO4, analyseur LHT00SU1 à 12 MHz, export `.sr`). Les colonnes « Conditions » restent à compléter. La procédure est dans `docs/test_generator.md` §6, l'analyse avec `firmware/hal/esp32s3/tools/analyse_sr.py`.

Les chiffres ci-dessous sont les erreurs du générateur, à soustraire des mesures de la carte V3.

## Conditions de mesure

| Élément | Valeur |
|---|---|
| Date | *(à compléter)* |
| Carte | ESP32-S3-DevKitC-1, révision et module : *(à compléter)* |
| Commit du générateur | *(à compléter)* |
| Broche de sortie | GPIO4 |
| Câblage | GPIO4 → analyseur D0 (direct ou résistance 1 kΩ) ; masse commune : *(à confirmer)* |
| Analyseur | LHT00SU1, 12 MHz |
| Incertitude d'un échantillon | 83 ns à 12 MHz |
| Déclenchement | front descendant sur D0 (capture armée avant la commande) |
| Wi-Fi / BLE / USB | *(à compléter)* |

## Résultats

Min, max, moyenne et écart-type sur les fronts relevés. Les valeurs aberrantes sont exclues et signalées.

| Commande | Grandeur | N | Min | Max | Moyenne | Écart-type | Capture |
|---|---|---|---|---|---|---|---|
| `SQUARE 1000 4` | période | 4 166 | 1000,000 µs | 1000,083 µs | 1000,043 µs | 0,042 µs | `test.sr`, 4,2 s |
| `SQUARE 1000 4` | largeur haute | 4 166 | 500,000 µs | 500,083 µs | 500,022 µs | 0,037 µs | idem |
| `SQUARE 1000 4` | largeur basse | 4 166 | 500,000 µs | 500,083 µs | 500,021 µs | 0,036 µs | idem |
| `SQUARE 10000 4` | période | 166 657 | 100,000 µs | 100,083 µs | 100,004 µs | 0,018 µs | `SQUARE 10000.sr`, 16,7 s |
| `SQUARE 10000 4` | largeur haute | 166 658 | 50,000 µs | 50,083 µs | 50,002 µs | 0,013 µs | idem |
| `SQUARE 10000 4` | largeur basse | 166 657 | 50,000 µs | 50,083 µs | 50,002 µs | 0,013 µs | idem |
| `SQUARE 100000 4` | période | 3 285 653 | 10,000 µs | 10,083 µs | 10,0004 µs | 0,0060 µs | `SQUARE 100000.sr`, 32,9 s |
| `SQUARE 100000 4` | largeur haute | 3 285 653 | 5,000 µs | 5,083 µs | 5,0004 µs | 0,0055 µs | idem |
| `SQUARE 100000 4` | période | 1 012 933 | 9,917 µs | 10,083 µs | 10,0004 µs | 0,0065 µs | `SQUARE 100000 4.sr`, 16,7 s, capture courte |
| `SQUARE 100000 4` | largeur haute | 1 012 933 | — | — | 5,0022 µs | 0,0134 µs | idem |
| `TRAIN 100 10000 1000 4` | largeur basse | 999 | 100,000 µs | 100,083 µs | 100,004 µs | 0,018 µs | `tRAIN 100 10000 1000 4.sr`, 16,7 s |
| `TRAIN 100 10000 1000 4` | période entre fronts descendants | 998 | 10 000,417 µs | 10 000,5 µs | 10 000,4 µs | — | idem |
| `TRAIN 100 10000 20 4` | largeur basse | 19 | 100,000 µs | 100,083 µs | 100,004 µs | — | `TRAIN 100 10000 20 4.sr`, 16,7 s |

**Valeurs aberrantes exclues** :
- `SQUARE 1000` : aucune.
- `SQUARE 10000` : aucune dans la capture de 16,7 s.
- `SQUARE 100000`, capture longue (32,9 s) : 5 périodes entre 50 µs et 6 040 µs, regroupées à 6,07 s et 15,50 s. Non reproduites dans la capture courte (une seule période à 43 µs, à 10,13 s). Cause non établie.
- `TRAIN 100 10000 1000 4` : 1 intervalle à 10 117 µs, sur 999.
- `TRAIN 100 10000 20 4` : aucune.

**Mesures non statistiques** :
- `PULSE 100 4` : une impulsion basse de 100,000 µs, à 238 µs après le début de la capture. Autour, un niveau bas de 0 à 238 µs et un niveau bas de 57,5 µs après une impulsion haute d'un échantillon. N = 1, donc pas une statistique. La mesure de référence pour la largeur est le `TRAIN`.

**Valeurs théoriques** (calcul de `tg_core.c`) : `SQUARE 1000` → période 1000 µs ; `SQUARE 10000` → 100 µs ; `SQUARE 100000` → 10 µs (demi-période 5 µs) ; `PULSE 100` → 100 µs ; `TRAIN 100 10000 N 4` → N impulsions de 100 µs, période 10 000 µs.

## Défauts constatés et état

| Défaut | État |
|---|---|
| Repos final du `TRAIN` : broche basse après la dernière impulsion | **Corrigé** (rappel de fin de transmission puis remise au repos par GPIO, option B). Vérifié sur `TRAIN 100 10000 20 4` et `TRAIN 100 10000 1000 4` : broche haute à la fin. |
| Une impulsion manquante dans le `TRAIN` (19 pour 20 demandées) | **Corrigé**, avec une réserve (voir ci-dessous). `loop_count` est passé de `count - 1` à `count`. Le driver RMT d'ESP-IDF traite `loop_count == 1` comme « pas de boucle » (`components/esp_driver_rmt/src/rmt_tx.c`, lignes 547-548), ce qui suggère que la valeur est le nombre total de transmissions. Avant correction, `TRAIN … 20` donnait 19 impulsions au total ; après, 20. |
| Première impulsion du `TRAIN` plus longue (230 à 238 µs au lieu de 100 µs) | **Ouvert.** Présente sur toutes les captures déclenchées, y compris celle de 1000 impulsions (217 µs). Cause non établie : le déclenchement tombe sur cette impulsion. À tester avec une capture lancée avant le déclenchement. |
| Un intervalle à 10 117 µs dans le `TRAIN` de 1000 | **Ouvert**, une occurrence. |
| À-coups du `SQUARE 100000` (capture longue) | **Ouvert.** Non reproduits sur la capture courte. |

**Réserve sur la correction du `loop_count`** : la capture `TRAIN … 20` avant et après correction est cohérente avec le diagnostic. Elle est en revanche contredite par une capture antérieure de 1000 impulsions, qui donnait 1000 impulsions au total avant la correction. Le diagnostic doit donc être vérifié à nouveau sur une capture de 1000 impulsions faite avec la version actuelle, en comptant les impulsions complètes et la première à part.

## Points restants

1. Première impulsion du `TRAIN` : capture lancée avant le déclenchement, pour voir si elle reste à 230 µs.
2. Reproductibilité : une deuxième capture de `SQUARE 1000`, et une deuxième capture de `SQUARE 100000` longue, pour voir si les à-coups reviennent.
3. `PULSE 100` : à refaire avec la même méthode, si on veut une mesure isolée.
4. Base de temps de l'analyseur : non vérifiée (pas de correction de ppm).
5. Conditions de mesure (tableau du haut) à compléter.

## Campagne de correction (firmware `1f7e236`, eot_level = niveau de repos)

Captures 12 MHz, déclenchement sur front descendant de D0, capture armée avant la commande. Impulsions réelles comptées hors bas initial (voir ci-dessous).

| Capture | Impulsions réelles | Largeur | Période | Niveau final | Remarques |
|---|---|---|---|---|---|
| `PULSE 100 4` (1 capture) | 1 | 100,000 µs | — | haut | Réplique de 100,0 µs, 0,08 µs après la fin de la vraie impulsion. Défaut |
| `TRAIN 100 10000 1 4` (1 capture) | 1 | 100,000 µs | — | haut | Pas de seconde impulsion à 10 ms (avant correction : 66-68 µs) |
| `TRAIN 100 10000 2 4` (1 capture) | 2 | 100,000 µs | 10 000,4 µs | haut | Impulsions aux positions 0,145 ms et 10,145 ms |
| `TRAIN 100 300 5 4` (1 capture) | 5 | 100,000 µs | 300,0 µs | haut | Première impulsion réelle à 0,139 ms, donc à 100 µs |
| `TRAIN 100 1000 5 4` (1 capture) | 5 | 100,000 µs | 1000,0 µs | haut | |
| `TRAIN 100 10000 500 4` (1 capture) | 500 | 100,000 µs | 10 000,4 µs | haut | Fin de capture au niveau haut. Le `STOP` n'est pas testé ici |

**Bas initial** : toutes les captures commencent par un bas de 133,9 à 144,5 µs, à `t = 0`, avant la première impulsion réelle. Sa largeur varie d'une capture à l'autre, sans rapport avec la largeur programmée. Il est donc probablement lié au déclenchement, mais je ne l'ai pas démontré. Il n'est pas compté comme impulsion.

**Ce que ça dit des hypothèses** :
- H1 (bas de fin = `eot_level`) : confirmée sur `TRAIN 1` : la seconde impulsion de 66-68 µs à 10 ms a disparu. Pour `PULSE`, un défaut subsiste (réplique), donc H1 ne suffit pas.
- H2 (découpage des longs intervalles) : infirmée pour l'impulsion initiale. Le `TRAIN 300 5` a sa première impulsion réelle à 100 µs. La longue première impulsion des captures précédentes était le bas initial.
- H3 : la tâche de règlement n'a plus de rôle visible sur le repos final : toutes les captures finissent au niveau haut.

**Reste ouvert** :
- Réplique de `PULSE` : une seconde impulsion de 100 µs apparaît après la vraie. Hypothèse : le marqueur de fin du motif (symbole `{0,0,0,0}` ajouté par `tg_build_symbols`) est copié, puis le driver ajoute son propre marqueur. À tester en retirant le symbole de fin de `tg_build_symbols`.
- `STOP` : niveau haut après `STOP`, 10 fois : 1 seule capture, non faite.
- Niveau D0 bas avant la première commande : non étudié.
- Base de temps de l'analyseur (ppm) : non vérifiée.

### Correction de la réplique de PULSE (firmware du commit suivant `1f7e236`, repos de 1 µs)

- Cause retenue : le repos après l'impulsion ne durait qu'un tick (0,1 µs). La trame était rejouée une fois (seconde impulsion de 100 µs à 0,08 µs de la première).
- Ce qui n'était pas la cause : le terminateur `{0,0,0,0}` de `tg_build_symbols` (retiré, réplique toujours présente, 4 captures).
- Après correction, `PULSE 100 4`, 3 captures (12 MHz, déclenchement front descendant) : une seule impulsion de 100,0 µs, pas de réplique, niveau haut ensuite. Fichiers : `PULSE 100 4 1.sr`, `2.sr`, `3.sr`.
- Ces captures ne font que 0,4 ms : elles suffisent pour l'impulsion, pas pour un comptage sur la durée.

### Bas parasite avant chaque motif : canal RMT unique (2026-12-02)

**Voie D0 de l'analyseur défaillante.** Le 2026-12-02, la voie D0 a donné des bas trop longs, d'une durée au hasard (impulsions de 100 µs lues de 114 à 3804 µs, créneaux 1 kHz réduits à quelques hauts). Le défaut est apparu avec deux firmwares, dont `3f6d53d` qui donnait sur D0 des créneaux propres 30 min plus tôt (`SQUARE 1000 4 controle6 3f6d53d.sr` : 6056 demi-périodes sur 6064 entre 490 et 510 µs). Au repos, D0 restait stable (60 s sans front descendant). Sur D1, même câblage, tout est propre. On ne sait pas depuis quand D0 faiblit : les captures faites sur D0 avant cette date sont à reprendre si elles comptent. Les mesures ci-dessous sont toutes sur D1.

**Cause du bas initial.** Le « bas initial » de la campagne ci-dessus (133,9 à 144,5 µs, supposé lié au déclenchement) n'est pas un artefact. C'est la création du canal RMT : la broche est à 0 entre la connexion du canal et le premier démarrage d'une transmission. `3f6d53d` recréait le canal à chaque commande, donc chaque motif en était précédé.

| Capture (D1, 12 MHz, 8,3 s, 1 capture chacune) | Firmware | Mesuré |
|---|---|---|
| `PULSE 100 4 D1 controle12 3f6d53d.sr` : PULSE, PULSE, STOP, PULSE, PULSE | `3f6d53d` (canal recréé à chaque commande) | 4 impulsions de 100,000 µs, chacune précédée d'un bas de 138,0 à 142,1 µs puis d'un haut de 0,25 à 0,33 µs |
| `MIXTE D1 controle15 separe.sr` | essai intermédiaire, canal recréé pour SQUARE et TRAIN | bas de création de 115,8 à 134,8 µs avant chaque SQUARE et avant le PULSE qui suit un SQUARE ou un STOP ; la trame de repos ne le supprime pas |
| `MIXTE D1 controle16 canal unique.sr` : PULSE, SQUARE, STOP, PULSE, SQUARE, PULSE pendant le SQUARE, STOP | canal unique (essai) | aucun bas parasite ; SQUARE : 2999 et 3039 demi-périodes de 500,000 à 500,083 µs ; PULSE : 100,000 à 100,083 µs |
| `MIXTE D1 controle17 final.sr` : PULSE, SQUARE, STOP, PULSE, TRAIN 100 1000 5, PULSE, SQUARE, PULSE pendant le SQUARE, STOP | canal unique (version commitée) | aucun bas parasite ; 5 PULSE de 100,000 µs ; SQUARE : 1999 et 2039 demi-périodes de 500,000 à 500,083 µs ; TRAIN : 5 impulsions de 100,000 µs, repos de 900,000 à 900,083 µs ; niveau haut à la fin |

**Correction (`tg_app.c`).** Un seul canal RMT, ouvert au démarrage sur la broche par défaut, suivi d'une trame courte au niveau de repos. Il est réutilisé tant que la broche ne change pas. `STOP`, ou une commande reçue pendant un motif en cours, interrompt la transmission (`rmt_disable` puis `rmt_enable`) sans supprimer le canal.

**Ce qui reste du défaut** :
- Le bas de création (environ 120 µs) existe encore au démarrage et à chaque changement de broche. Au démarrage, il tombe avant toute commande. Le changement de broche n'est pas mesuré.
- Une commande reçue pendant un `SQUARE` coupe la demi-période en cours (haut de 469,2 µs au lieu de 500 µs avant le `PULSE` de controle17).
- Une seule capture par configuration : pas de statistique sur la reproductibilité.
- Non mesuré : base de temps de l'analyseur (ppm). Les mesures T6 sont ci-dessous.

### Mesures T6 (D1, firmware `bf5781a`, 2026-12-02)

Captures 12 MHz, 8,3 s, déclenchement sur front descendant de D1, une capture par ligne. Commandes envoyées toutes les 600 à 700 ms. Toutes les commandes ont répondu `OK`.

| Capture | Commandes | Mesuré |
|---|---|---|
| `T6 PULSE 100 4 x10 D1.sr` | `PULSE 100 4` ×10 | 10 impulsions, toutes de 100,000 µs. Aucun bas parasite. Niveau haut entre les impulsions et à la fin |
| `T6 TRAIN 1 x3 TRAIN 2 x3 D1.sr` | `TRAIN 100 10000 1 4` ×3, puis `TRAIN 100 10000 2 4` ×3, puis `STATUS` | `TRAIN 1` : 1 impulsion de 100,000 µs, 3 fois sur 3. `TRAIN 2` : 2 impulsions de 100,000 à 100,083 µs, période 10 000,417 µs, 3 fois sur 3. `STATUS` : `mode=IDLE` |
| `T6 STOP apres TRAIN 500 x10 D1.sr` | (`TRAIN 100 10000 500 4`, `STOP` 300 ms après) ×10, puis `STATUS` | 10 fois sur 10 : le train s'arrête au `STOP` (30 à 34 impulsions par train, période 10 000,417 à 10 000,500 µs), puis la broche reste au niveau haut jusqu'au train suivant (repos de 320 à 360 ms). `STATUS` : `mode=IDLE` |

**Impulsion coupée par `STOP`** : 3 fois sur 10, le `STOP` est arrivé pendant une impulsion. La dernière impulsion du train ne dure alors que 27,167, 17,000 et 6,917 µs. Le `STOP` est immédiat : il ne laisse pas finir l'impulsion en cours. Une carte V3 qui mesure ce signal verrait une impulsion courte en plus.

*Corrigé ensuite, voir « STOP sans impulsion coupée » ci-dessous.*

**Écart de période** : la période d'un train de 10 ms mesure 10 000,417 µs (de 10 000,417 à 10 000,500 µs), soit +42 ppm environ. C'est cohérent avec la moyenne de 1000,043 µs de `SQUARE 1000`. Cet écart peut venir du quartz de l'ESP32 ou de la base de temps de l'analyseur : sans référence externe, on ne peut pas trancher.

### STOP sans impulsion coupée, changement de broche sans recréer le canal (2026-12-02)

Décision : `STOP`, ou une nouvelle commande pendant un motif, laisse finir l'impulsion en cours. Pour `SQUARE` et `TRAIN`, le mode boucle du RMT est coupé : le matériel finit la passe en cours puis s'arrête au niveau de repos. Pour `PULSE`, on attend la fin de la transmission. Une commande sur une autre broche déplace le canal (`rmt_tx_switch_gpio`) au lieu de le recréer.

Captures 12 MHz, 8,3 s, déclenchement sur front descendant de D1, une capture par ligne. Toutes les commandes ont répondu `OK`, et `STATUS` a répondu `mode=IDLE` à la fin.

| Capture | Commandes | Mesuré |
|---|---|---|
| `STOP fin impulsion TRAIN 1000 2000 x10 D1.sr` | (`TRAIN 1000 2000 1000 4`, `STOP` 300 ms après) ×10 | 10 fois sur 10, pas d'impulsion coupée : les 1525 impulsions mesurent de 1000,000 à 1000,083 µs. Niveau haut après chaque `STOP` |
| `STOP fin impulsion SQUARE 1000 D1.sr` | (`SQUARE 1000 4`, `STOP`) ×5, puis (`SQUARE 1000 4`, `PULSE 100 4`) ×3 | `STOP` : 5 fois sur 5, toutes les demi-périodes actives de 500,000 à 500,083 µs. `PULSE` pendant le `SQUARE` : le créneau finit sa période, puis l'impulsion de 100,000 µs part 19,8 à 19,9 ms plus tard |
| `Changement broche 4-5 D1 D2.sr` (GPIO4 sur D1, GPIO5 sur D2) | `PULSE 100 4`, `PULSE 100 5` ×2, `PULSE 100 4`, `SQUARE 1000 5`, `PULSE 100 4` pendant le créneau, `PULSE 100 5`, `STOP` | GPIO4 : 3 impulsions de 100,000 µs, aucun bas parasite. GPIO5 : 3 impulsions de 100,000 µs, créneau de 511 demi-périodes actives de 500,000 à 500,083 µs, fini proprement avant le `PULSE` sur GPIO4. Les deux broches finissent au niveau haut |

**Limites** :
- GPIO5 est resté bas depuis le démarrage jusqu'à sa première commande (630 ms ici) : le firmware ne pilote pas une broche avant de la viser. Elle passe au repos 107 µs avant sa première impulsion.
- Le retard d'environ 20 ms d'une commande lancée pendant un motif vient de l'attente par ticks FreeRTOS (10 ms).
- Non mesuré : `SQUARE` à demi-période très courte (proche de 500 kHz), `STOP` pendant une impulsion longue (plusieurs secondes).
- Une seule capture par cas.

*Premier point corrigé ensuite, voir « Broches au repos au démarrage » ci-dessous.*

### Broches au repos au démarrage (2026-12-02)

Décision : une liste réglable `CONFIG_TF_TG_BOOT_PINS` (par défaut `4,5`) passe en sortie au repos au début de `app_main`. Les autres broches restent non pilotées, pour ne pas forcer ce qui serait branché dessus (dont la LED RGB de la DevKit).

Capture `Demarrage broches repos 4 5 D1 D2.sr` : 12 MHz, 8,3 s, GPIO4 sur D1, GPIO5 sur D2. Reset de la carte par RTS pendant l'acquisition, puis `PULSE 100 4` 2 s plus tard, `PULSE 100 5` 1 s après, `STATUS`. La console a affiché `TG ready pin=4 idle=1`, toutes les commandes ont répondu `OK`, et `STATUS` a répondu `mode=IDLE pin=5`.

| Voie | Mesuré (temps depuis le début de la capture, qui démarre au bas du reset) |
|---|---|
| D1 / GPIO4 | bas jusqu'à 298,930 ms, puis haut. Bas de 141,167 µs à 299,655 ms (ouverture du canal RMT au démarrage). Impulsion de 100,000 µs à 2048,837 ms. Fin au niveau haut |
| D2 / GPIO5 | bas jusqu'à 299,057 ms, puis haut sans interruption jusqu'à l'impulsion de 100,000 µs à 3108,871 ms. Fin au niveau haut |

**Lecture** : GPIO5 est au repos 2,8 s avant sa première commande, au lieu d'être bas jusqu'à elle comme avant. Pendant les 299 ms qui suivent le reset, le firmware ne tourne pas encore : les deux broches sont lues à 0. Le bas de 141 µs sur GPIO4 au démarrage est le défaut de création du canal, connu (116 à 145 µs) et placé avant toute commande.

**Limites** : une seule capture. Le moment exact du reset par rapport au début de la capture n'est pas connu (la capture démarre déjà au niveau bas), donc les 299 ms sont une borne basse.

### SQUARE 500 kHz, STOP pendant une impulsion longue, limite des motifs répétés (2026-12-02)

Captures 12 MHz, 8,3 s, GPIO4 sur D1, déclenchement sur front descendant. Le délai de réponse est mesuré par le script PC (écriture de la commande jusqu'à la ligne de réponse), pas par l'analyseur.

**`SQUARE 500k STOP D1.sr`** — (`SQUARE 500000 4`, `STOP`), (`SQUARE 500000 4`, `PULSE 100 4`), (`SQUARE 500000 4`, `STOP`), puis `STATUS` → `mode=IDLE`.

| Mesure | Résultat |
|---|---|
| Demi-périodes basses (3 salves, 2 289 894 au total) | 11, 12 ou 13 échantillons, soit 0,917 à 1,083 µs ; 12 échantillons (1,000 µs) dans 99,96 % des cas. L'écart de ±1 échantillon est la résolution de l'analyseur à 12 MHz |
| Hauts internes | 11 à 13 échantillons, même répartition |
| Période moyenne (chaque salve) | 2,000086 µs, soit 499 978,6 Hz (+43 ppm, même écart qu'à 1 kHz) |
| Première et dernière demi-période de chaque salve | 1,000 µs : pas de demi-période coupée au départ ni au `STOP` |
| `PULSE 100 4` pendant le créneau | 100,000 µs, 20,0 ms après la fin du créneau |
| Délai de réponse de `STOP` | 34 et 26 ms |

**`STOP impulsion longue D1.sr`** — `PULSE 3000000 4`, puis `STOP` 44 ms plus tard.

| Mesure | Résultat |
|---|---|
| Impulsion | 3 000 128,333 µs (+43 ppm), entière |
| Réponse de `STOP` | 2981 ms : `STOP` attend la fin de l'impulsion, comme prévu |

La même capture a montré un **défaut** : `TRAIN 2000000 3000000 3 4` a répondu `OK`, mais la console a d'abord affiché l'erreur du driver `E rmt: encoding artifacts can't exceed hw memory block for loop transmission`. La broche est restée basse 3 559,5 ms sans interruption, jusqu'au `STOP` suivant, qui l'a coupée. Cause, lue dans `rmt_tx.c` : un motif en boucle doit tenir en entier dans la mémoire du canal (2 blocs de 48 symboles, marque de fin comprise) ; sinon le driver écrit ce message et transmet quand même un motif tronqué.

**Correction** (décision du 2026-12-02 : refuser plutôt que relancer par logiciel) : `tg_check_loop_fit` refuse un motif en boucle de plus de 95 symboles avec `ERR pattern_too_long`, avant de toucher au canal. Limites qui en découlent : `SQUARE` à partir de 2 Hz, `TRAIN` de période jusqu'à environ 0,6 s.

**`Limite boucle RMT D1.sr`** (après correction) — `SQUARE 2 4`, `TRAIN 2000000 3000000 3 4`, `SQUARE 1 4`, `STOP`, `TRAIN 100 600000 3 4`, `STATUS`.

| Mesure | Résultat |
|---|---|
| `TRAIN 2000000 3000000 3 4`, `SQUARE 1 4` | `ERR pattern_too_long` (réponse en 28 et 23 ms) |
| `SQUARE 2 4` | 7 bas de 250 010,667 à 250 010,750 µs, période 500 021,417 à 500 021,500 µs (+43 ppm). Pas interrompu par les deux commandes refusées. `STOP` répond en 527 ms, après la fin de la période |
| `TRAIN 100 600000 3 4` | 3 impulsions de 100,000 µs, période 600 025,667 à 600 025,750 µs (+43 ppm) |
| `STATUS` final | `mode=IDLE pin=4` |

**Limites** : une capture par cas. Les seuils exacts (95 et 96 symboles) sont testés sur l'hôte, pas à l'analyseur : seuls les cas ci-dessus l'ont été.

### Contrôle sur le firmware final 6bb9107 (2026-12-02)

Les captures précédentes ont été faites sur des versions intermédiaires. Ces deux-ci refont le démarrage et `STOP` sur le binaire de `6bb9107`, compilé avec `CONFIG_TF_TEST_GENERATOR=y` (`idf.py build` n'a rien recompilé, aucun fichier firmware modifié hors commit) et reflashé. 12 MHz, 8,3 s, déclenchement sur front descendant de D1.

**`Reset sans commande 6bb9107 D1 D2.sr`** — reset par RTS pendant l'acquisition, aucune commande de signal, puis `STATUS` → `mode=IDLE pin=4`. Console : `TG ready pin=4 idle=1`.

| Voie | Mesuré (depuis le début de la capture, au bas du reset) |
|---|---|
| D1 / GPIO4 | bas jusqu'à 298,811 ms, puis haut. Bas de 126,583 µs à 299,549 ms (ouverture du canal RMT), puis haut jusqu'à la fin |
| D2 / GPIO5 | bas jusqu'à 298,941 ms, puis haut jusqu'à la fin |

D1 n'est donc pas haut sans interruption dès le reset : le bas d'ouverture du canal (116 à 145 µs déjà mesurés) reste présent une fois au démarrage, avant toute commande.

**`TRAIN 100 10000 500 STOP x10 6bb9107 D1.sr`** — (`TRAIN 100 10000 500 4`, `STOP` 300 ms après) ×10, puis `STATUS` → `mode=IDLE pin=4`.

| Mesure | Résultat |
|---|---|
| Salves | 10, de 32 à 36 impulsions (338 au total) |
| Largeur | 100,000 à 100,083 µs pour les 338 impulsions : aucune coupée par `STOP` |
| Période | 10 000,417 à 10 000,500 µs |
| Réponse de `STOP` | `OK` en 33 à 46 ms, 10 fois sur 10 |
| Niveau final | haut |

**Limites** : une capture par cas, `STOP` toujours envoyé 300 ms après le `TRAIN` (son instant dans la période n'est pas maîtrisé).
