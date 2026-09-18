# 9. Stratégie de test et de mesure du timing réel

Ce document ne contient **aucun chiffre définitif** — c'est le protocole qui produira les chiffres réels en Phase 7 (et sera complété à ce moment-là). Tant qu'une ligne "Résultat" n'est pas remplie, considérer la caractéristique comme **non garantie**.

## 9.1 Points de test matériels à prévoir dès la conception

- Chaque sortie logique (générique et spécialisée) doit être accessible sur un point de test/header dédié, indépendamment du connecteur vers la charge — pour brancher un oscilloscope ou un analyseur logique sans perturber le montage réel.
- Prévoir une **sortie "marqueur/sync"** dédiée, activée par le moteur à des instants définis (ex. début de séquence, chaque transition de nœud si un mode debug matériel est activé), pour servir de référence de déclenchement (trigger) sur l'instrument de mesure.
- Les points de test doivent être accessibles aussi bien sur le montage de développement (Phases 5-10) que sur le PCB final (Phase 11) — à spécifier dans le brochage du PCB.

## 9.2 Mode générateur de test intégré

Conformément à la demande (§13), le firmware doit exposer un mode de test générant, sur une sortie choisie, des signaux de référence :

- créneau 1 kHz, 10 kHz, 100 kHz (rapport cyclique 50 %) ;
- impulsion unique de largeur configurable (pour valider spécifiquement le cas FLASH 100 µs de l'exemple gouttes d'eau) ;
- train d'impulsions à intervalle configurable (pour mesurer le jitter d'une temporisation répétée, ex. DELAY).

Ce mode doit être implémenté **au-dessus des mêmes blocs/HAL que l'exécution normale** (mêmes exécuteurs `PULSE_OUTPUT`/`DELAY` que ceux utilisés par un programme utilisateur -- `TIMER` a été retiré du catalogue le 2026-09-17 comme doublon de `DELAY`), afin que la mesure caractérise le chemin réel et non un firmware de test séparé qui donnerait des résultats non représentatifs.

## 9.3 Catégories de mesure et méthode

| Caractéristique | Définition | Méthode de mesure |
|---|---|---|
| **Résolution nominale** | Valeur de configuration du périphérique (ex. `resolution_hz`) | Lecture de la configuration — ce n'est **pas** une mesure, juste ce qui a été demandé au matériel |
| **Précision** | Écart entre la durée programmée et la durée réellement produite | Mesure directe scope/analyseur logique, sur un échantillon de N occurrences |
| **Jitter** | Dispersion de cette durée réelle d'une occurrence à l'autre | Écart-type et écart pic-à-pic sur l'échantillon de N mesures |
| **Latence** | Délai entre un événement d'entrée (front capteur) et la réaction en sortie | Mesure deux canaux (entrée + sortie) sur le même instrument, déclenchement sur le front d'entrée |
| **Largeur d'impulsion réelle** | Durée effective d'une impulsion de sortie par rapport à la consigne | Mesure directe scope sur la sortie, fronts montant/descendant |
| **Synchronisation inter-sorties** | Écart temporel entre deux sorties censées être simultanées ou avoir un déphasage connu | Mesure deux canaux simultanés |

Protocole de mesure minimal pour chaque ligne du tableau ci-dessus, une fois les tests réalisés en Phase 7 :

- **N ≥ 1000** occurrences par mesure (sauf contrainte physique justifiée et documentée) ;
- rapporter min / max / moyenne / écart-type / percentiles (p50, p95, p99) — pas seulement une moyenne ;
- documenter systématiquement les **conditions de test** : Wi-Fi actif/inactif, BLE actif/inactif, USB connecté et en train de streamer des logs ou non, configuration d'épinglage de cœur utilisée ([08](08-synchronisation.md) §8.1) — car ces conditions changent le résultat et doivent être reproductibles.
- préciser l'instrument utilisé et sa propre résolution/précision (un oscilloscope ou analyseur logique a lui-même une incertitude, à ne pas ignorer si elle est du même ordre de grandeur que la mesure).

## 9.4 Gabarit de résultats (à remplir en Phase 7)

**Mesures internes du 2026-09-18 (ESP32-S3, vraie cible)** : les trois dernières lignes du tableau viennent des horodatages `TF_LOG_NODE_EXEC` du firmware lui-même (compteur GPTimer, 1 tick = 1 µs), relevés après la bascule du moteur sur sa tâche Core 1. Elles bornent la **contribution logicielle** et rien d'autre : elles disent quand le moteur a *décidé* d'exécuter un bloc, pas quand la broche a réellement changé d'état. La colonne "Instrument" est donc vide à dessein, et ces lignes ne closent aucune exigence de Phase 7 -- elles servent surtout à écarter l'hypothèse "le moteur est lent" sans avoir à sortir un oscilloscope. Le script de relevé n'est pas versionné (usage ponctuel) ; il reproduit trois programmes triviaux et lit `GET_LOG`.

**Première ligne réelle (2026-09-17), à titre indicatif seulement** : mesurée sur un **ESP32-C3** (carte de développement disponible en attendant l'ESP32-S3 du projet), pas la cible finale, et via `esp_rom_delay_us` (attente logicielle bornée par `hal_now_ticks()`/`esp_timer`), pas une alarme matérielle GPTimer arrimée à une IRQ. Elle prouve que le moteur `engine/`+`protocol/` (aucune modification) s'exécute correctement sur du vrai silicium et donne un premier ordre de grandeur, mais **ne remplace pas** la vraie campagne de Phase 7 sur ESP32-S3 avec instrument externe (colonne "Instrument" volontairement vide ici : mesuré en interne par le firmware lui-même, pas à l'oscilloscope). Voir [firmware/hal/esp32c3_poc/](../firmware/hal/esp32c3_poc/) pour le code exact.

| Bloc / périphérique testé | Conditions | Instrument | N | Min | Max | Moyenne | Écart-type | Résultat |
|---|---|---|---|---|---|---|---|---|
| DELAY 5000µs (ESP32-C3, `esp_timer`+`esp_rom_delay_us`, PoC jetable) | Core unique (pas de Wi-Fi/BLE actif), mesure interne (pas de streaming USB pendant le test) | Aucun (auto-mesuré par le firmware via `hal_now_ticks`) | 200 | 5003.0 µs | 5010.0 µs | 5004.08 µs | 0.83 µs | **Indicatif seulement — pas la cible finale, voir note ci-dessus** |
| DELAY (GPTimer, ESP32-S3, vraie cible) | Wi-Fi off, USB idle, Core1 pinné | *(à compléter)* | — | — | — | — | — | **TBD** |
| PULSE FLASH 100 µs (RMT) | *(à compléter)* | *(à compléter)* | — | — | — | — | — | **TBD** |
| WAIT PHOTOGATE → FLASH (latence bout-en-bout) | *(à compléter)* | *(à compléter)* | — | — | — | — | — | **TBD** |
| Deux vannes parallèles (déphasage 20 ms vs 35 ms) | *(à compléter)* | *(à compléter)* | — | — | — | — | — | **TBD** |
| GPIO standard vs GPIO dédié (latence front→réaction) | *(à compléter)* | *(à compléter)* | — | — | — | — | — | **TBD** |
| Impulsion longue 1 s (train de symboles RMT, ajoutée 2026-09-18) | Largeur électrique réelle en sortie, pas la valeur journalisée | Oscilloscope obligatoire | — | — | — | — | — | **TBD** |
| Niveau de la broche après `hal_pulse_abort()` (STOP en cours d'impulsion) | Vérifier que la sortie retombe bien au repos | Oscilloscope obligatoire | — | — | — | — | — | **TBD** |
| Latence d'avancement du moteur depuis la tâche Core 1 (au lieu de l'ISR, bascule 2026-09-18) | Écart entre l'échéance armée et l'exécution effective du bloc suivant | Aucun (auto-mesuré par le firmware via les horodatages `node_exec`) | 5 | +36 µs | +41 µs | +39 µs | ~2 µs | **Indicatif — mesure interne, pas à l'oscilloscope** |
| Enchaînement d'un bloc au suivant (aucun délai) | Chaîne de 10 sorties consécutives, mêmes conditions | Aucun (idem) | 10 | 6 µs | 45 µs* | 7 µs (médiane) | — | **Indicatif — \*les 2 premiers écarts (23/45 µs) couvrent la configuration paresseuse du GPIO au premier usage** |
| Surcoût d'une Convergence (MERGE) | Branche gagnante sans délai contre branche à 200 ms | Aucun (idem) | 1 | — | — | 41 µs | — | **Indicatif — mesure interne** |

## 9.5 Critère de sortie de Phase 7

La Phase 7 n'est considérée validée que lorsque :

1. chaque ligne du tableau §9.4 est remplie avec des mesures réelles et reproductibles ;
2. les résultats sont reportés dans [07-timing-esp32s3.md](07-timing-esp32s3.md), en remplaçant les ⚠️ correspondants par les valeurs mesurées et leurs conditions ;
3. si un résultat mesuré est incompatible avec un besoin de l'application (ex. jitter trop grand pour la photographie de gouttes), l'architecture ([06](06-moteur-de-blocs.md)/[07](07-timing-esp32s3.md)) est révisée avant de poursuivre en Phase 8, plutôt que d'ignorer l'écart.
