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
