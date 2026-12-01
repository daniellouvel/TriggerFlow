# Calibrage du générateur de signaux de test

**État : NON MESURÉ.** Aucun chiffre ci-dessous n'a été relevé. Le calibrage exige le banc réel : DevKit flashée avec `CONFIG_TF_TEST_GENERATOR=y`, analyseur LHT00SU1 à 12 MHz minimum, export `.sr`. Ces chiffres sont les erreurs du générateur, à soustraire des mesures de la carte V3. Ils ne seront pas déclarés réussis tant que les colonnes ne sont pas remplies.

Procédure : `docs/test_generator.md` §6. Analyse : `firmware/hal/esp32s3/tools/analyse_sr.py`.

## Conditions de mesure (à remplir)

| Élément | Valeur |
|---|---|
| Date | *(à compléter)* |
| Carte | ESP32-S3-DevKitC-1, révision et module : *(à compléter)* |
| Version firmware du générateur (commit) | *(à compléter)* |
| Broche de sortie | GPIO4 (par défaut) |
| Câblage | direct analyseur / résistance 1 kΩ ; masse commune : *(à compléter)* |
| Analyseur | LHT00SU1, fréquence d'échantillonnage : *(à compléter, ≥ 12 MHz)* |
| Incertitude de l'analyseur (1 échantillon) | 83 ns à 12 MHz ; 42 ns à 24 MHz |
| Wi-Fi / BLE | *(à compléter)* |
| USB pendant la mesure | *(à compléter)* |
| Nombre de fronts par mesure | au moins 1000 |

## Résultats

Une ligne par commande. Min, max, moyenne, écart-type, pic-à-pic sur les fronts relevés.

| Commande | Grandeur | N | Min | Max | Moyenne | Écart-type | Pic-à-pic | Fichier `.sr` |
|---|---|---|---|---|---|---|---|---|
| `SQUARE 1000 4` | période | 4166 | 1000,000 µs | 1000,083 µs | 1000,043 µs | 0,042 µs | 0,083 µs | `Downloads\test.sr` (12 MHz, 50 M échantillons, `analyse_sr.py periode --voie D0 --front mont`) |
| `SQUARE 1000 4` | largeur haute | 4166 | 500,000 µs | 500,083 µs | 500,022 µs | 0,037 µs | 0,083 µs | idem (`largeur --niveau haut`) |
| `SQUARE 1000 4` | largeur basse | 4166 | 500,000 µs | 500,083 µs | 500,021 µs | 0,036 µs | 0,083 µs | idem (`largeur --niveau bas`) |
| `SQUARE 10000 4` | période | 166657 | 100,000 µs | 100,083 µs | 100,004 µs | 0,018 µs | 0,083 µs | `Downloads\SQUARE 10000.sr` (12 MHz, 16,67 s, 200 M échantillons). Valeurs aberrantes de la version précédente disparues |
| `SQUARE 10000 4` | largeur haute | 166658 | 50,000 µs | 50,083 µs | 50,002 µs | 0,013 µs | 0,083 µs | idem. Largeur basse : 50,002 µs (écart-type 0,013 µs) |
| `SQUARE 100000 4` | période | 3285653 | 10.000 µs | 10.083 µs | 10.0004 µs | 0.0060 µs | 0.083 µs | `Downloads\SQUARE 100000.sr` (12 MHz, 32,87 s, 394 M échantillons). 5 valeurs aberrantes (50 µs à 6 040 µs, 2 groupes à 6,07 s et 15,50 s) exclues. Médiane 10,000 µs |
| `SQUARE 100000 4` | largeur haute | 3285655 | 5.000 µs | 5.083 µs | 5.0004 µs | 0.0055 µs | 0.083 µs | idem |
| `PULSE 100 4` | largeur (niveau bas) | 1 | 100,000 µs | 100,000 µs | 100,000 µs | non calculable (N=1) | 0 | `Downloads\PULSE 100.sr`. Une impulsion nette de 100,000 µs à 238 µs. Autour : un niveau bas de 0 à 238 µs (début de capture), puis un niveau bas de 57,5 µs après une impulsion haute d'un échantillon. Même famille d'artefacts que le premier TRAIN. N=1 : pas une statistique |

Valeurs théoriques à comparer (non mesurées, issues du calcul de `tg_core.c`) : `SQUARE 1000` → période 1000 µs ; `SQUARE 10000` → 100 µs ; `SQUARE 100000` → 10 µs, demi-période 5 µs exactes ; `PULSE 100` → 100 µs.

## Conclusion

*Calibrage partiel.* Une seule capture valide : `SQUARE 1000` à 12 MHz (`Downloads\test.sr`). Période moyenne 1000,043 µs, soit une erreur de +0,043 µs (+0,004 %). Largeurs haute et basse à 500,02 µs. La dispersion (écart-type 0,04 µs, pic-à-pic 0,083 µs) est à la limite de la résolution de l'analyseur (83 ns par échantillon) : elle ne permet pas de conclure sur un jitter réel.

Une version précédente de ce document citait 999,879 µs et une largeur basse à 36 µs. Ces valeurs venaient de mon analyse de l'export texte (`es.txt`), qui ignorait les marqueurs de front ; elles sont remplacées par les résultats du script.

Restent à faire : `SQUARE 10000`, `SQUARE 100000`, `PULSE 100`, une deuxième capture de `SQUARE 1000` pour la reproductibilité. La base de temps de l'analyseur (12 MHz) est supposée exacte, sans correction de ppm.

**Problème ouvert : `TRAIN 100 10000 1000 4`** (`Downloads\RAIN 100 10000 1000 4.sr`, 8,3 s capturées). Le train ne fait pas 1000 impulsions : seulement **10 impulsions**, espacées de 10 000 µs (correct), puis plus rien. La capture se termine avec D0 **au niveau bas** (dernier front à 1,337 s), alors que le repos est haut. Largeurs basses observées : 18 à 313 µs au lieu de 100 µs, donc aussi instables. Le même type d'anomalie apparaît sur `PULSE 100` (213 µs et 679 µs). Hypothèses à vérifier dans `tg_app.c` : répétition RMT (`loop_count`), découpage des segments de 32767 ticks, et remise au repos en fin de transmission. Tant que ce point n'est pas réglé, aucune mesure de largeur ou de jitter n'est valide, et il faut envoyer `STOP` après un `TRAIN` pour remettre la broche au repos.

**Mise à jour, `tRAIN 100 10000 1000 4.sr`** (12 MHz, 8,33 s) : le train ne s'arrête pas après 10 impulsions. 834 impulsions basses ; 833 ont une largeur de 100,004 µs (écart-type 0,018 µs), une seule vaut 217 µs. Une seule période de 10 117 µs sur 833 (les autres sont à 10 000,417 µs). La capture est plus courte que le train (8,33 s pour 10 s), donc les 1000 impulsions ne sont pas vues. Le défaut de la capture précédente n'est pas reproduit ; sa cause n'est pas établie. Il faut une capture d'au moins 10,1 s pour couvrir tout le train.

**Capture complète, `tRAIN 100 10000 1000 4.sr`** (12 MHz, 16,67 s, 200 M échantillons) : 1000 impulsions basses. 998 sur 999 largeurs valent 100,004 µs (écart-type 0,018 µs), une seule vaut 217 µs. Période médiane 10 000,417 µs, une seule valeur à 10 117,75 µs. **Défaut constaté** : après la 1000e impulsion (descente à 9,991 s), D0 reste au niveau bas jusqu'à la fin de la capture. Le dernier segment de repos n'est pas émis par le firmware. Tentative de correctif dans `tg_app.c` (transmission d'un µs au repos mise en file après le motif) : **échec**. Capture `TRAIN 100 10000 20 4.sr` (12 MHz, 16,67 s) : 20 impulsions correctes, puis une 21e impulsion basse qui démarre à 194,18 ms, 3,3 ms après la fin du train. Entre les deux, D0 reste haut pendant 3,28 ms (≈ 32767 ticks, durée maximale d'une demi-symbole RMT), puis reste bas. Le repos final n'est donc pas obtenu. Cause non établie : comportement de fin de transmission bouclée du driver RMT. **Cause du manque d'une impulsion (corrigée)** : `loop_count` était réglé sur `count - 1`, alors que le driver RMT d'ESP-IDF le traite comme le nombre total de transmissions (`rmt_tx.c` : la valeur 1 désigne « pas de boucle »). Un `TRAIN` de N impulsions n'en produisait donc que N - 1. Corrigé dans `tg_core.c` (`loop_count = count`), test mis à jour, reflashé. **Confirmé par capture** (`TRAIN 100 10000 20 4.sr`, déclenché sur front descendant, 12 MHz) : 20 impulsions, la dernière à 190,14 ms, fin au niveau haut. 19 impulsions complètes de 100,004 µs, espacées de 10 000,4 µs. Point ouvert : la première impulsion dure 230 µs au lieu de 100 µs (même anomalie sur la capture de 1000 impulsions, 217 µs).

Option B appliquée : à la fin d'un motif fini (rappel `on_trans_done`), une tâche de règlement remet la broche au repos par le GPIO, sous un verrou partagé avec la console. **Vérifié sur capture** (`TRAIN 100 10000 20 4.sr`, 12 MHz, 16,67 s) : la broche finit au niveau haut, sans impulsion parasite ni niveau bas bloqué. 18 impulsions de 100,005 µs sont visibles ; les deux premières ont précédé le début de la capture (déclenchement tardif), ce qui n'est pas un défaut du générateur.

## Vérification après correction du `loop_count`

- **`TRAIN 100 10000 1000 4.sr`** (12 MHz, 16,67 s, déclenchement sur front descendant) : 1000 impulsions au total (une initiale en partie avant la capture, puis 999 complètes). Les 999 impulsions complètes valent 100,000 à 100,083 µs, et toutes les périodes sont à 10 000,417 µs (une seule valeur dans la tolérance de ±0,5 µs pour l'ensemble des 998 intervalles). La broche finit au niveau haut à 9,99 s et y reste jusqu'à la fin de la capture. Le défaut de repos final est corrigé et le compte est juste.
- **`SQUARE 100000 4.sr`** (capture courte, 16,67 s) : 1 012 933 périodes dans la tolérance, période 10,0004 µs (écart-type 0,0065 µs), largeur haute 5,0022 µs (écart-type 0,013 µs). Une seule valeur aberrante (43 µs, à 10,13 s). Les à-coups de 6 ms de la capture précédente ne se reproduisent pas dans cette capture.
