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
| DELAY (GPTimer, ESP32-S3, vraie cible) | Carte V3, firmware 0.3.6, Wi-Fi actif ; écart au délai programmé, latence sans DÉLAI retranchée | Analyseur logique 12 MHz | 1000 (100 µs) | +3,91 µs (médiane, 100 µs) | +7,91 µs (médiane, 50 ms) | — | 0,18 à 0,34 µs | **Mesuré 2026-12-02, voir §9.4.1** — Wi-Fi off non mesuré |
| PULSE FLASH 100 µs (RMT) | Carte V3, firmware 0.3.6, Flash 1 en sortie d'optocoupleur | Analyseur logique 12 MHz | 1884 | 102,17 µs | 102,33 µs | 102,28 µs | 0,04 µs | **Mesuré 2026-12-02, voir §9.4.1** |
| WAIT PHOTOGATE → FLASH (latence bout-en-bout) | Carte V3, firmware 0.3.6, `INPUT` (Entrée 1) → `FLASH_TRIGGER` (Flash 1) | Analyseur logique 12 MHz | 1884 | 48,50 µs | 62,83 µs | 49,20 µs | 0,73 µs | **Mesuré 2026-12-02, voir §9.4.1** |
| WAIT PHOTOGATE → FLASH (latence bout-en-bout), pire cas | Carte V3, firmware 0.3.7 (240 MHz), 3 clients Wi-Fi, page web rechargée | Analyseur logique 4 MHz | 9000 | 20,50 µs | 58,75 µs | 21,25 µs (médiane) | 0,90 µs | **Mesuré 2026-12-03, voir §9.4.1** |
| WAIT PHOTOGATE → FLASH (latence bout-en-bout), sortie lancée depuis l'interruption | Carte V3, firmware 0.3.10, 2 clients Wi-Fi | Analyseur logique 4 MHz | 10000 | 5,50 µs | 7,50 µs | 6,25 µs (médiane) | 0,31 µs | **Mesuré 2026-12-03, voir §9.4.1** |
| DELAY → FLASH, délai compté par le RMT du flash, en plus du délai | Carte V3, firmware 0.3.11, 2 clients Wi-Fi | Analyseur logique 4 MHz | 870 (1 ms) | +5,50 µs | +6,75 µs | +6,25 µs (médiane, 1 ms) | 0,31 µs | **Mesuré 2026-12-03, voir §9.4.1** |
| WAIT PHOTOGATE → FLASH (latence bout-en-bout), mode tir | Carte V3, firmware 0.3.11, Wi-Fi coupé (`shoot_mode`) | Analyseur logique 4 MHz | 2499 | 5,50 µs | 6,75 µs | 6,00 µs (médiane) | 0,31 µs | **Mesuré 2026-12-03, voir §9.4.1** |
| WAIT PHOTOGATE → FLASH par la tâche moteur (après `Convergence`), pire cas | Carte V3, firmware 0.3.11, 3 clients Wi-Fi, page web rechargée | Analyseur logique 4 MHz | 1046 | 37,00 µs | 101,00 µs | 41,50 µs (médiane) | 13,25 µs | **Mesuré 2026-12-03, voir §9.4.1** |
| Vanne 1, entrée → ouverture puis durée d'impulsion | Carte V3, firmware 0.3.6, vraie électrovanne 12 V 2,5 W | Analyseur logique 4 MHz | 150 (5 ms) | 31,75 µs | 51,25 µs | 33,34 µs | 3,26 µs | **Mesuré 2026-12-03, voir §9.4.1** |
| Deux vannes parallèles (déphasage 20 ms vs 35 ms) | *(à compléter)* | *(à compléter)* | — | — | — | — | — | **TBD** |
| GPIO standard vs GPIO dédié (latence front→réaction) | *(à compléter)* | *(à compléter)* | — | — | — | — | — | **TBD** |
| Impulsion longue 1 s (train de symboles RMT, ajoutée 2026-09-18) | Largeur électrique réelle en sortie, pas la valeur journalisée | Oscilloscope obligatoire | — | — | — | — | — | **TBD** |
| Niveau de la broche après `hal_pulse_abort()` (STOP en cours d'impulsion) | Vérifier que la sortie retombe bien au repos | Oscilloscope obligatoire | — | — | — | — | — | **TBD** |
| Latence d'avancement du moteur depuis la tâche Core 1 (au lieu de l'ISR, bascule 2026-09-18) | Écart entre l'échéance armée et l'exécution effective du bloc suivant | Aucun (auto-mesuré par le firmware via les horodatages `node_exec`) | 5 | +36 µs | +41 µs | +39 µs | ~2 µs | **Indicatif — mesure interne, pas à l'oscilloscope** |
| Enchaînement d'un bloc au suivant (aucun délai) | Chaîne de 10 sorties consécutives, mêmes conditions | Aucun (idem) | 10 | 6 µs | 45 µs* | 7 µs (médiane) | — | **Indicatif — \*les 2 premiers écarts (23/45 µs) couvrent la configuration paresseuse du GPIO au premier usage** |
| Surcoût d'une Convergence (MERGE) | Branche gagnante sans délai contre branche à 200 ms | Aucun (idem) | 1 | — | — | 41 µs | — | **Indicatif — mesure interne** |

### 9.4.1 Mesures à l'analyseur sur la carte V3 (2 et 3 décembre 2026)

Premières mesures avec un instrument externe sur la carte V3 de production. Elles remplissent une partie du tableau ci-dessus. Elles ne valident pas la Phase 7 à elles seules (voir les limites en fin de section).

**Montage commun**

- Carte V3, firmware de production **0.3.6** (processeur à 160 MHz), sauf pour les essais signalés comme tels.
- Analyseur logique CWAV USBee AX (pilote fx2lafw), lu avec PulseView. Échantillonnage à 12 MHz (pas de 83 ns) ou à 4 MHz (pas de 250 ns). La précision de son horloge n'est pas connue.
- Voies de l'analyseur :
  - D1 : sortie du générateur de test (un second ESP32, commande `TRAIN`), reliée à l'Entrée 1 de la carte ;
  - D2 : sortie Flash 1, côté optocoupleur, active basse ;
  - D3 : drain du MOSFET de la vanne 1, à travers un pont 10 kΩ / 3,3 kΩ ; bas = vanne commandée.
- La latence est mesurée du front montant de D1 au front de sortie. Elle comprend donc tout l'étage d'entrée (comparateur), le firmware et l'étage de sortie.
- Wi-Fi actif, avec 2 à 3 clients connectés. Pour les mesures de latence du flash, une page web de la carte était rechargée pendant la capture. USB natif branché, au repos pendant la capture.
- Programme : `START` → `LOOP` → `INPUT` (Entrée 1, front montant) → bloc de sortie → retour au `LOOP`.

**Flash 1 (`FLASH_TRIGGER`, impulsion 100 µs, RMT)**

| Mesure | N | Min | p50 | p95 | p99 | Max | Moyenne | Écart-type |
|---|---|---|---|---|---|---|---|---|
| Latence Entrée 1 → Flash 1, page web rechargée | 1884 | 48,50 µs | 49,17 µs | 49,58 µs | 51,25 µs | 62,83 µs | 49,20 µs | 0,73 µs |
| Même mesure, autre capture | 1000 | 48,50 µs | 49,08 µs | 49,58 µs | 50,17 µs | 55,58 µs | 49,14 µs | 0,44 µs |
| Largeur réelle de l'impulsion de 100 µs | 1884 | 102,17 µs | 102,25 µs | 102,33 µs | 102,33 µs | 102,33 µs | 102,28 µs | 0,04 µs |

La largeur est lue en sortie de l'optocoupleur HCPL-063L. Les 2,3 µs en trop peuvent venir en partie de l'asymétrie des fronts de l'optocoupleur. Ils n'ont pas été séparés de la part du RMT.

**Bloc `DELAY` entre l'entrée et le flash**

Écart = durée mesurée de l'entrée au flash − délai programmé − 49,17 µs (latence médiane sans `DELAY`).

| Délai programmé | N | Mesure entrée → flash (p50) | Écart-type | Écart au délai (médiane) |
|---|---|---|---|---|
| 100 µs | 1000 | 153,08 µs | 0,34 µs | +3,91 µs |
| 1 ms | 551 | 1 053,08 µs | 0,29 µs | +3,91 µs |
| 8 ms | 864 | 8 053,58 µs | 0,29 µs | +4,41 µs |
| 50 ms | 60 | 50 057,08 µs | 0,18 µs | +7,91 µs |

- L'écart vaut environ +3,9 µs fixes, plus environ 80 millionièmes de la durée.
- La part proportionnelle peut venir de l'horloge de la carte comme de celle de l'analyseur : elle n'est pas attribuée.
- Décision du 2026-12-02 : pas de correction dans le firmware tant que l'origine n'est pas établie.
- Sur 8 ms et 50 ms, une impulsion d'entrée par capture est restée sans réaction (864 sur 865, 60 sur 61). La cause n'a pas été cherchée.

**Vanne 1 (`VALVE`, sortie GPIO native, fin d'impulsion par `esp_timer`)**

Mesures faites d'abord sur une résistance de 2,2 kΩ (charge factice), puis sur une vraie électrovanne 12 V de 2,5 W (environ 0,21 A). Elles ne montrent que la commande électrique de la bobine, pas l'ouverture mécanique de la vanne.

Mode impulsion (`state: "pulse"`) sur la vraie vanne, à 4 MHz :

| Durée programmée | N | Ouverture après l'entrée : min / p50 / p99 / max | Durée ouverte (p50) | Écart à la durée : min / p50 / max | Écart-type de la durée |
|---|---|---|---|---|---|
| 5 ms | 150 | 31,75 / 32,00 / 45,25 / 51,25 µs | 5 009,50 µs | +8,75 / +9,50 / +15,00 µs | 0,60 µs |
| 20 ms | 80 | 31,75 / 32,00 / 51,50 / 51,50 µs | 20 010,75 µs | +9,75 / +10,75 / +11,75 µs | 0,40 µs |
| 100 ms | 20 | 31,75 / 34,12 / 51,25 / 51,25 µs | 100 016,62 µs | +15,75 / +16,62 / +17,50 µs | 0,54 µs |

Mode `VALVE` on → `DELAY` → `VALVE` off sur la vraie vanne, à 4 MHz :

| Délai programmé | N | Ouverture après l'entrée : min / p50 / max | Fermeture comptée depuis l'entrée : min / p50 / max | Écart-type de la fermeture |
|---|---|---|---|---|
| 5 ms | 150 | 26,25 / 28,88 / 47,75 µs | 5 030,25 / 5 031,00 / 5 039,00 µs | 1,40 µs |
| 20 ms | 80 | 26,25 / 34,50 / 47,75 µs | 20 031,50 / 20 032,00 / 20 042,00 µs | 2,80 µs |
| 100 ms | 20 | 34,50 / 37,88 / 47,75 µs | 100 038,00 / 100 043,50 / 100 053,25 µs | 4,19 µs |

- **Charge factice et vraie vanne donnent les mêmes résultats**, à la microseconde près. Par exemple, l'écart de durée médian en mode impulsion vaut +9,6, +10,7 et +16,5 µs sur la résistance, contre +9,5, +10,8 et +16,6 µs sur la vanne. Sur la résistance, 1000 impulsions de 5 ms ont été mesurées, à 12 MHz : ouverture à 31,92 µs en médiane, 77,08 µs au maximum.
- **Le mode impulsion compte la durée à partir de l'ouverture.** La durée ouverte est très régulière (écart-type ≤ 0,6 µs). Elle dépasse d'environ 9 µs, plus environ 70 millionièmes de la durée.
- **Le mode on → `DELAY` → off compte à partir de l'entrée** (horodatage absolu, [08](08-synchronisation.md)). Un retard d'ouverture raccourcit d'autant la durée ouverte : corrélation de −0,85 à −0,96 entre retard d'ouverture et durée.
- **Coupure de l'alimentation pendant un essai (2026-12-03).** Pendant deux trains sur la vraie vanne, le +12 V a disparu de toute la carte au bout de 1,5 à 2 s. Signes : vanne muette, relais muet, D3 bas alors que la vanne était commandée éteinte. Il n'est revenu qu'après une manipulation de l'alimentation, et la cause précise n'est pas connue (bloc secteur ou contact du jack suspectés). Les mesures ci-dessus ont été refaites ensuite, sans nouvelle coupure. Le firmware a toujours commandé correctement la sortie pendant l'incident.

**Essais de réduction de la latence du flash (firmwares temporaires, non livrés)**

Ces firmwares n'ont été ni commités ni livrés. Les chiffres montrent seulement ce qu'une évolution pourrait apporter.

| Essai | N | Min | p50 | p99 | Max | Écart-type |
|---|---|---|---|---|---|---|
| Processeur à 240 MHz | 117 | 33,58 µs | 34,17 µs | 34,67 µs | 34,67 µs | 0,30 µs |
| 240 MHz + impulsion RMT préparée à l'avance | 222 | 20,92 µs | 21,42 µs | 21,92 µs | 22,25 µs | 0,30 µs |
| Tir direct depuis l'interruption d'entrée | 1000 | 3,33 µs | 3,92 µs | 4,42 µs | 28,67 µs* | 0,83 µs |

\* Le maximum de 28,67 µs correspond au premier tir de la capture.

La deuxième ligne a ensuite été livrée dans le firmware 0.3.7 (voir ci-dessous).

**Firmware 0.3.7 (processeur à 240 MHz, impulsion RMT préparée à l'avance), 3 décembre 2026**

Même montage et même programme que pour la 0.3.6, analyseur à 4 MHz.

| Mesure | N | Min | p50 | p99 | p99,9 | Max | Écart-type |
|---|---|---|---|---|---|---|---|
| Latence Entrée 1 → Flash 1, 2 clients Wi-Fi, page non rechargée | 1000 | 20,75 µs | 21,25 µs | — | — | 22,42 µs | 0,29 µs |
| Pire cas : latence Entrée 1 → Flash 1, 3 clients Wi-Fi, page web rechargée depuis un téléphone | 9000 | 20,50 µs | 21,25 µs | 23,00 µs | 30,00 µs | 58,75 µs | 0,90 µs |

- **Pire cas** : 9 trains de 1000 impulsions à 100 Hz, une capture par train. Aucune impulsion d'entrée sans réaction. Un dixième train était prévu : sa capture est perdue (l'analyseur s'était arrêté de lui-même).
- **Retards rares** : 40 tirs au-dessus de 25 µs, 9 au-dessus de 30 µs, 5 au-dessus de 40 µs, aucun au-dessus de 60 µs. Les 10 plus lents : 30 ; 31,25 ; 37 ; 37,5 ; 37,5 ; 41 ; 44,5 ; 46,5 ; 52,5 ; 58,75 µs. Ils sont répartis sur 5 trains sur 9.
- **Les instants des rechargements de page n'ont pas été notés.** On ne peut donc pas dire si les retards rares coïncident avec eux. Leur cause n'a pas été cherchée.
- **Comparaison avec la 0.3.6** : la médiane passe de 49,17 à 21,25 µs. Le maximum passe de 62,83 µs (N = 1884) à 58,75 µs (N = 9000) : les retards rares demeurent, avec la même ampleur, au-dessus d'une base plus basse.
- **Autres vérifications sur la 0.3.7**, sur Flash 1 et la vanne 1 :
  - largeur de l'impulsion de flash de 100 µs : 102,30 µs ;
  - vanne 1 : ouverture 21,75 µs après l'entrée, impulsion de 5 ms mesurée à 5 006,75 µs ;
  - un `STOP` envoyé pendant une impulsion préparée de 2 s la coupe à 501,36 ms ;
  - une impulsion de 4 s (trop longue pour être préparée, envoyée par le pilote RMT) mesure 4 000 295 µs, et les impulsions de 100 µs qui l'encadrent mesurent 102,25 à 102,50 µs ;
  - quatre flashs commandés en même temps, trois fois : les quatre sont journalisés et Flash 1 mesure 102,25 µs. Les flashs 2 à 4 n'étaient pas reliés à l'analyseur.

**Firmware 0.3.9 : références avant le tir depuis l'interruption, 3 décembre 2026**

Analyseur à 4 MHz, même montage.

- **Mode tir (`START` avec `shoot_mode`, Wi-Fi coupé), Entrée 1 → Flash 1** : 9 trains de 1000, N = 9000, aucune impulsion sans réaction. Min 20,50 ; p50 21,25 ; p99 22,25 ; p99,9 26,50 ; max 27,00 µs. 72 valeurs au-dessus de 25 µs, toutes dans le même train (montée lente de 24 à 27 µs, cause inconnue), aucune au-dessus de 30 µs. Un dixième train : non mesuré (capture arrêtée d'elle-même).
- **Entrée 1 → `DELAY` → Flash 1, Wi-Fi actif (2 clients)**, temps en plus du délai : +24,00 µs en médiane à 100 µs et à 1 ms (N = 1000 chacun), +24,50 µs à 8 ms (N = 1000), +27,50 µs à 50 ms (N = 60). Max : +26,25 ; +28,25 ; +25,25 ; +28,25 µs.

**Firmware 0.3.10 (sorties lancées depuis l'interruption), 3 décembre 2026**

Les sorties natives qui suivent une `Entrée` ou un `DELAY` sont préparées par le moteur et lancées par l'interruption qui termine l'attente (front d'entrée ou alarme GPTimer), voir `firmware/CHANGELOG.md`. Même montage, analyseur à 4 MHz, Wi-Fi actif avec 2 clients pendant toutes les mesures (page web non rechargée).

| Mesure | N | Min | p50 | p99 | Max | Écart-type | 0.3.9 (p50) |
|---|---|---|---|---|---|---|---|
| Entrée 1 → Flash 1 (10 trains de 1000 à 100 Hz) | 10 000 | 5,50 µs | 6,25 µs | 6,75 µs | 7,50 µs | 0,31 µs | 21,25 µs |
| Entrée 1 → `DELAY` 100 µs → Flash 1, en plus du délai | 1000 | +9,25 µs | +10,00 µs | +10,50 µs | +22,75 µs | 0,51 µs | +24,00 µs |
| Idem, `DELAY` 1 ms | 1000 | +9,50 µs | +10,00 µs | +10,50 µs | +10,75 µs | 0,31 µs | +24,00 µs |
| Idem, `DELAY` 8 ms | 1000 | +10,00 µs | +10,50 µs | +11,00 µs | +13,00 µs | 0,34 µs | +24,50 µs |
| Idem, `DELAY` 50 ms | 60 | +13,00 µs | +13,50 µs | +14,10 µs | +14,25 µs | 0,30 µs | +27,50 µs |

- **Aucune impulsion d'entrée sans réaction et aucune impulsion en double** sur toutes ces captures (un seul front de sortie par période d'entrée). Largeur de l'impulsion de flash de 100 µs : 102,00 à 102,25 µs.
- **Délai 100 µs** : une seule valeur au-dessus de +15 µs (+22,75 µs) sur 1000. Cause non cherchée.
- **Pourquoi environ +10 µs avec un délai et 6,25 µs sans** : le délai est compté à partir du moment où la tâche moteur traite le front, pas de l'interruption elle-même. C'est l'explication la plus probable ; elle n'a pas été vérifiée. **Corrigé avec la 0.3.11 : cette explication était fausse.** Le délai part déjà de l'heure lue dans l'interruption d'entrée ; l'écart vient du chemin de l'alarme GPTimer (voir la 0.3.11 plus bas).

Vanne 1 (vraie électrovanne 12 V, D3) :

| Programme | N | Mesure | Min | p50 | Max | Écart-type |
|---|---|---|---|---|---|---|
| Entrée → `VALVE` on → `DELAY` 5 ms → `VALVE` off | 300 | ouverture après l'entrée | 4,75 µs | 4,75 µs | 5,00 µs | 0,12 µs |
| | | fermeture comptée depuis l'entrée | 5 013,00 µs | 5 013,75 µs | 5 014,25 µs | 0,31 µs |
| Entrée → `DELAY` 1 ms → `FLASH_TRIGGER` (Flash 1) et `VALVE` impulsion 5 ms en parallèle | 300 | Flash 1 après l'entrée | 1 009,50 µs | 1 010,00 µs | 1 010,50 µs | 0,31 µs |
| | | ouverture de la vanne après l'entrée | 1 007,75 µs | 1 008,25 µs | 1 009,00 µs | 0,31 µs |
| | | durée ouverte de la vanne | 5 006,75 µs | 5 007,00 µs | 5 052,25 µs | 2,97 µs |

- **Comparaison avec la 0.3.6** (mode on/off, 5 ms) : ouverture 28,88 → 4,75 µs en médiane, fermeture 5 031,00 → 5 013,75 µs.
- **Durée de l'impulsion de vanne** : 2 valeurs sur 300 sont trop longues (5 031,50 et 5 052,25 µs). L'ouverture vient de l'interruption, mais la fermeture reste programmée par la tâche moteur (`esp_timer`), ce qui pourrait l'expliquer. Non démontré.
- `hardware_smoke_test.py` : 15 scénarios sur 15 réussis sur la 0.3.10.
- **Non mesuré sur la 0.3.10** : flashs 2 à 4 et vannes 2 à 6 (pas de voie d'analyseur libre), mode tir avec Wi-Fi coupé, rechargement de page web pendant la capture, sorties après un `Si`/`Logique`/`Convergence` (elles ne passent pas par l'interruption).

**Firmware 0.3.11 (délai compté par le RMT du flash), 3 décembre 2026**

Pour Entrée → `DELAY` fixe → Flash (ou caméra, ou sortie impulsion), le canal RMT est préchargé avec le repos pendant le délai puis l'impulsion, et l'interruption d'entrée le démarre : l'alarme GPTimer n'intervient plus. Voir `firmware/CHANGELOG.md`. Même montage, analyseur à 4 MHz, Wi-Fi actif avec 2 clients. Les captures de 12,5 s ne couvrent qu'environ 870 des 1000 fronts d'un train.

Une première image 0.3.11 lisait l'heure du front après avoir lancé le flash dans l'interruption d'entrée ; la vanne en parallèle s'ouvrait alors à +14,00 µs (min +13,50, max +14,50, N = 300). L'image corrigée lit l'heure en premier. Les deux colonnes ci-dessous disent sur quelle image chaque mesure a été faite.

| Mesure | Image | N | Min | p50 | p99 | Max | Écart-type | 0.3.10 (p50) |
|---|---|---|---|---|---|---|---|---|
| Entrée 1 → Flash 1, sans délai | corrigée | 835 | 5,50 µs | 6,00 µs | 6,75 µs | 6,75 µs | 0,31 µs | 6,25 µs |
| Entrée 1 → `DELAY` 100 µs → Flash 1, en plus du délai | corrigée | 881 | +5,50 µs | +6,00 µs | +6,75 µs | +8,00 µs | 0,31 µs | +10,00 µs |
| Idem, `DELAY` 100 µs | première | 890 | +5,50 µs | +6,25 µs | +6,75 µs | +6,75 µs | 0,31 µs | +10,00 µs |
| Idem, `DELAY` 1 ms | corrigée | 870 | +5,50 µs | +6,25 µs | +6,75 µs | +6,75 µs | 0,31 µs | +10,00 µs |
| Idem, `DELAY` 1 ms | première | 869 | +5,50 µs | +6,25 µs | +6,75 µs | +6,75 µs | 0,31 µs | +10,00 µs |
| Idem, `DELAY` 8 ms | première | 880 | +6,00 µs | +6,75 µs | +7,25 µs | +7,25 µs | 0,31 µs | +10,50 µs |
| Idem, `DELAY` 50 ms | première | 60 | +9,25 µs | +9,75 µs | +10,35 µs | +10,50 µs | 0,29 µs | +13,50 µs |

- **Aucune impulsion manquante ni en double** sur ces captures. Largeur du flash de 100 µs : 102,00 à 102,25 µs.
- **Le délai ne coûte plus rien de plus qu'un tir direct** : environ 6 µs dans les deux cas, contre 6,25 et +10,00 µs en 0.3.10.
- **50 ms** : +3,5 µs de plus qu'à 1 ms, le même écart qu'en 0.3.10 (+13,50 contre +10,00). Il grandit avec la durée, ce qui correspond à un écart d'horloge de l'analyseur d'environ 70 ppm. Non vérifié avec une autre référence.

Flash 1 et Vanne 1 en parallèle, image corrigée (Entrée → `DELAY` 1 ms → `FLASH_TRIGGER` et `VALVE` impulsion 5 ms, N = 300) :

| Mesure | Min | p50 | p99 | Max | Écart-type | 0.3.10 (p50) |
|---|---|---|---|---|---|---|
| Flash 1 après l'entrée | 1 005,50 µs | 1 006,25 µs | 1 006,75 µs | 1 006,75 µs | 0,31 µs | 1 010,00 µs |
| ouverture de la vanne après l'entrée | 1 007,50 µs | 1 008,00 µs | 1 008,50 µs | 1 008,50 µs | 0,30 µs | 1 008,25 µs |
| durée ouverte de la vanne | 5 006,75 µs | 5 007,00 µs | 5 007,00 µs | 5 007,00 µs | 0,12 µs | 5 007,00 µs |

- La vanne reste sur l'alarme GPTimer (pas de RMT) : son ouverture ne change pas. Les 2 durées trop longues de la 0.3.10 ne sont pas revenues sur ces 300 ; un seul relevé, cela ne prouve pas qu'elles ont disparu.

STOP et PAUSE pendant le délai, image corrigée (Entrée → `DELAY` 2 s → Flash 1, un front par essai, capture de 25 s) :

- **STOP 0,5 s après le front** : aucun flash.
- **Témoin** (START, front, rien d'autre) : un flash 2,000 s après le front.
- **PAUSE 0,5 s après le front, reprise 0,5 s plus tard** : un seul flash, 2,502 s après le front, aucun à 2 s. Le flash lancé par l'interruption a bien été arrêté, puis refait par le moteur à la reprise.
- **Latence du premier front après RESUME (4 décembre 2026, mode tir, analyseur 4 MHz, `resume_bench.py` : Entrée 1 → Flash 1 dans une boucle, 26 cycles PAUSE/RESUME, deux fronts à 100 ms après chaque reprise)** :

| Firmware | Premier front après RESUME (médiane, min–max) | Front suivant (médiane, max) |
|---|---|---|
| 0.3.12 | 24,13 µs (23,75–24,75), N = 26 | 6,00 µs (6,50), N = 26 |
| 0.3.13 (réarmement au RESUME, E3) | 6,00 µs (5,50–6,50), N = 26 | 6,00 µs (6,50), N = 26 |

  Avant E3, la PAUSE retirait le tir armé et le moteur faisait le flash à la reprise. Non mesuré : reprise pendant un DELAY armé sur l'alarme, tir en vol au moment de la PAUSE.
- **Sortie après une jonction (4 décembre 2026, mode tir, analyseur 4 MHz, `join_bench.py` : Entrée 1 → deux `DELAY` de 500 et 1000 µs → Flash 1 comme jonction, 1000 fronts à 20 ms)**, surcharge par rapport aux 1000 µs :

| Firmware | N | Médiane | Min–max | Impulsions de flash |
|---|---|---|---|---|
| 0.3.13 (jonction par le moteur) | 1000 | 24,00 µs | 23,50–30,00 µs | 1000 |
| 0.3.14 (jonction repliée, E5) | 1000 | 9,25 µs | 8,50–9,75 µs | 1000 |

  Autres cas, même banc (`join_bench.py --variant merge|valve`, `--shoot off`), 1000 fronts chacun, surcharge par rapport à la date de la branche gagnante :

| Cas | 0.3.13 (médiane, max) | 0.3.14 (médiane, max) |
|---|---|---|
| `Convergence` puis flash (mode tir) | 28,00 µs (34,00) | 9,25 µs (9,75) |
| Jonction = Vanne 1, impulsion 5 ms (mode tir) | 24,50 µs (40,50) | 7,75 µs (8,50) |
| Jonction = flash, Wi-Fi actif, sans client connecté | 24,00 µs (30,00) | 9,25 µs (10,00) |

  Non mesuré à 4 MHz : plus de deux branches, jonction en boucle avec PAUSE, clients Wi-Fi connectés (ces cas ont été mesurés ensuite à 24 MHz, voir plus bas). L'écart entre les 9,25 µs et les ~6 µs d'un `DELAY` → flash armé directement n'est pas expliqué.
- **Remesure à 24 MHz (4 décembre 2026, firmware 0.3.14, mode tir, même montage)**. L'analyseur annonce 48 MHz dans PulseView, mais ce réglage n'est pas utilisable.
  - *Validation de l'instrument* : 150 impulsions de 100 µs à 10 ms (`TRAIN 100 10000 150 4`), voie D1 seule, 3 voies actives. À **24 MHz** : largeur 100,000 à 100,042 µs (moyenne 100,004 µs, écart-type 0,012 µs), période 10 000,417 à 10 000,458 µs (écart-type 0,019 µs), 150 impulsions comptées, 100 000 000 d'échantillons reçus, dispersion d'un seul pas (0,042 µs). Deux captures complètes, résultats identiques. Une première capture à 24 MHz s'est arrêtée à 6,6 millions d'échantillons sans cause connue : vérifier le nombre d'échantillons de chaque fichier. À **48 MHz** : deux essais, la capture s'arrête après 1024 échantillons environ, sans impulsion. Les 43 ppm entre la période mesurée (10 000,43 µs) et la période demandée sont un écart entre l'horloge du générateur et celle de l'analyseur : on ne sait pas laquelle dérive.
  - *Résolution* : pas de 0,042 µs (au lieu de 0,25 µs). Les mesures de ce paragraphe sont à ±0,042 µs ; les mesures à 4 MHz gardent leur ±0,25 µs.
  - *Entrée 1 → Flash 1, sortie lancée par l'interruption* (`latency_bench.py --shoot on`, 1000 fronts à 10 ms) : min 5,500 µs, p50 **6,042 µs**, p95 6,458 µs, p99 6,500 µs, max 6,542 µs, écart-type **0,290 µs**, crête à crête 1,042 µs. Compteurs de perte de `GET_STATUS` à zéro à la fin.
  - *Jonction repliée, flash comme jonction* (`join_bench.py --variant barrier --shoot on`, 1000 fronts à 20 ms), surcharge par rapport aux 1000 µs : min +9,000 µs, p50 **+9,542 µs**, p95 +9,958 µs, max +10,042 µs, écart-type **0,289 µs**. 1000 mesures sur 1000. Compteurs de perte à zéro.
  - *`Convergence` puis flash* (`--variant merge`, 1000 fronts à 20 ms), surcharge par rapport aux 500 µs de la branche gagnante : min +8,958 µs, p50 **+9,500 µs**, p95 +9,958 µs, max +10,000 µs, écart-type 0,290 µs. 1000 mesures sur 1000, compteurs de perte à zéro.
  - *Jonction = Vanne 1, impulsion de 5 ms* (`--variant valve`, 1000 fronts à 20 ms, front descendant de D3), surcharge par rapport aux 1000 µs : min +7,292 µs, p50 **+7,833 µs**, p95 +8,292 µs, max +8,333 µs, écart-type 0,288 µs. 1000 mesures sur 1000, compteurs de perte à zéro. Le tableau ci-dessus donnait 7,75 µs à 4 MHz.
  - *Wi-Fi actif (`--shoot off`), 2 clients connectés au point d'accès (affichés par `GET_WIFI` au démarrage du banc), sans rechargement de page* : flash armé (1000 fronts à 10 ms) min 5,542 µs, p50 **6,083 µs**, p95 6,542 µs, max 6,625 µs, écart-type 0,290 µs ; compteurs de perte à zéro. Jonction repliée (flash comme jonction), surcharge par rapport aux 1000 µs : N = **930** sur 1000 (la capture de 500 M d'échantillons, 20,8 s, s'est terminée avant la fin du train de 20 s : ce sont des fronts non enregistrés, pas des fronts perdus par la carte), min +9,042 µs, p50 **+9,583 µs**, p95 +10,000 µs, max +10,083 µs, écart-type 0,288 µs ; compteurs de perte à zéro ; le nombre de clients n'a pas été relu pendant cette série. Dans les deux cas, le Wi-Fi actif avec 2 clients inactifs ne change rien de mesurable (au plus +0,04 µs sur la médiane, soit un pas d'échantillonnage). Non mesuré : page web rechargée pendant la capture, plus de 2 clients.
  - *Plus de deux branches* (`join_bench.py --variant barrier --branches 3|4 --shoot on`, mode tir ; branches `DELAY` de 500, 1000 et 750 µs (3 branches), plus 250 µs (4 branches), jonction barrière = flash, date attendue 1000 µs ; train de 20 s, capture de 500 M d'échantillons : les derniers fronts ne sont pas enregistrés, d'où N < 1000) :

| Branches | N | Surcharge p50 | Min–max | Écart-type | Hors de +8,95 à +10,10 µs |
|---|---|---|---|---|---|
| 2 (mesure précédente) | 1000 | +9,542 µs | +9,000 à +10,042 µs | 0,289 µs | 0 |
| 3 | 934 | +9,500 µs | +9,000 à +10,042 µs | 0,291 µs | 0 |
| 4 | 932 | +9,500 µs | +8,042 à +11,458 µs | 0,305 µs | 5 (+8,04, +8,62, +10,29, +10,88, +11,46 µs) |

  Compteurs de perte à zéro à la fin de chaque série. Aucune des mesures n'approche les +24 µs du chemin par le moteur : les jonctions à 3 et 4 branches sont donc bien repliées, avec une surcharge médiane inchangée. À 4 branches, 5 mesures sur 932 (0,5 %) sortent de la bande habituelle, de 0,9 à 1,5 µs au plus ; leur cause n'est pas connue (non recherchée : seule cette série les montre, avec la branche de 250 µs en plus). Chaque flash est apparié à un front d'entrée, aucun front sans réponse n'est signalé par l'outil d'analyse. **Série à 4 branches refaite** (même programme, capture à part, N = 828) : min +9,000 µs, p50 **+9,542 µs**, max +10,042 µs, écart-type 0,291 µs, crête à crête 1,042 µs, **aucune mesure hors bande**. Les 5 mesures hors bande de la première série ne sont pas revenues : sur deux séries, 5 mesures sur 932 puis 0 sur 828 ; cause toujours inconnue, le phénomène n'est pas reproduit. Chaque série garde ses propres captures, il n'y a pas assez de mesures pour conclure qu'il a disparu.
    - *`Convergence` à plus de 2 branches* (`--variant merge --branches 3|4`, date = branche la plus courte, surcharge calculée par rapport à elle ; N < 1000 pour la même raison de durée de capture) : 3 branches (500, 1000, 750 µs ; référence 500 µs), N = 827, min +8,250 µs, p50 **+9,458 µs**, max +11,667 µs, écart-type 0,311 µs ; 4 branches (référence 250 µs), N = 825, min +8,958 µs, p50 **+9,458 µs**, max +10,000 µs, écart-type 0,287 µs, crête à crête 1,042 µs. La médiane reste à +9,5 µs, comme à 2 branches (+9,500 µs). À 3 branches, la mesure maximale (+11,667 µs) est 1,7 µs au-dessus de la médiane : valeur isolée parmi 827, cause non recherchée. Compteurs de perte non relevés sur ces deux séries (relevés à zéro sur les autres). Non mesuré : plus de 4 branches, branches de dates très proches, jonction à plusieurs branches avec le Wi-Fi actif.
  - *Jonction repliée et PAUSE/RESUME* (`join_resume_bench.py`, jonction = flash, mode tir, firmware 0.3.14) :
    - **Premier front après RESUME** (`--mode after` : PAUSE, RESUME, 0,2 s, puis deux fronts à 100 ms ; branches de 500 et 1000 µs ; 21 cycles dans la capture, N = 42, chaque front d'entrée suivi d'un flash, aucun front sans réponse signalé) : premier front après RESUME (A) min +9,083 µs, p50 **+9,625 µs**, max +9,958 µs (N = 21) ; front suivant (B) min +9,042 µs, p50 **+9,625 µs**, max +9,917 µs (N = 21). La jonction est donc réarmée par RESUME : pas de retour au chemin par le moteur (~+24 µs). Deux autres captures de la même série se sont arrêtées avant la fin (2,3 s ; N = 4 et N = 10, mêmes valeurs entre +9,29 et +10,00 µs) : écartées de la statistique ci-dessus.
    - **PAUSE pendant que les branches attendent** (`--mode pending` : un front, PAUSE 30 ms plus tard, RESUME 0,25 s après ; branches de 50 et 100 ms ; 20 cycles lancés) : 15 flashs appariés (16 fronts d'entrée enregistrés ; le dernier flash tombe après la fin de la capture), un seul flash par front, délai front d'entrée → flash min 350,7 ms, p50 **351,2 ms**, max 352,3 ms. La durée PAUSE → RESUME lue sur l'horloge du PC vaut 251,6 à 253,5 ms (moyenne 252,5 ms) : le délai total correspond à 100 ms + durée de la pause à environ 1 ms près, donc le temps restant est conservé. Limite : la durée réelle de la pause n'est connue qu'à l'incertitude de l'horloge et du port série du PC (de l'ordre de la milliseconde) ; cette mesure ne prouve donc pas une précision de l'ordre de la microseconde sur le temps restant. Compteurs de perte à zéro (le champ `paused` reste à 0 : les fronts d'entrée envoyés pendant la PAUSE n'ont pas été testés).
    - **PAUSE sur une jonction à 3 branches** (`--mode pending --branches 3`, branches de 50, 100 et 75 ms, 20 cycles lancés) : 16 fronts d'entrée enregistrés, 16 flashs, un par front, délai min 350,95 ms, p50 **351,28 ms**, max 351,94 ms. Durée PAUSE → RESUME (horloge du PC) : 251,9 à 253,5 ms, moyenne 252,4 ms. Même résultat qu'à 2 branches : 100 ms + durée de la pause, à 1 ms près (limite de l'horloge du PC). Compteurs de perte à zéro.
    - **`DELAY` armé sur l'alarme du minuteur, puis PAUSE/RESUME** (`--mode delay` : un seul `DELAY` de 100 ms entre l'entrée et le flash, sans jonction ; PAUSE 30 ms après le front, RESUME 0,25 s après) : 16 fronts, 16 flashs, un par front, min 350,67 ms, p50 **351,08 ms**, max 351,62 ms. Le temps restant est conservé, comme pour la jonction. Même limite d'horloge du PC.
    - **Front d'entrée pendant la PAUSE** (`--mode inpause` : PAUSE, un front, RESUME ; branches de 500 et 1000 µs) : 10 fronts, **aucun flash**, compteur `lost.paused` = 10 à la fin. Conforme à la règle « une entrée reçue pendant la pause est perdue » : perdue mais comptée. (Une première capture inexploitable, arrêtée trop tôt, avait donné `lost.paused` = 15 pour 15 fronts envoyés.)
    - **PAUSE autour de la date du tir** (`--mode sweep` : branches de 50 et 100 ms, PAUSE envoyée de 95 à 147,5 ms après la commande du front, pas de 2,5 ms ; 15 fronts, 15 flashs) : un seul flash par front, jamais de flash perdu ni doublé, jamais de valeur intermédiaire. Les 7 pauses assez tôt donnent un flash à 350,9–351,9 ms (100 ms + pause) ; les 8 pauses arrivées après le départ donnent 100,016 à 100,017 ms (le flash était déjà parti). Limite : le décalage de la PAUSE est mesuré sur l'horloge du PC, à la milliseconde près, donc la fenêtre de quelques microsecondes autour de la date exacte du tir n'a pas été balayée finement ; seuls les deux cas francs sont observés.
    - Non mesuré : une PAUSE tombant dans la fenêtre de quelques microsecondes du départ exact du tir, une PAUSE sur une jonction à 4 branches.
  - *Ce que ça change* : (1) les 9,25 µs mesurés à 4 MHz se confirment (9,54 µs de médiane) ; l'écart avec le `DELAY` → flash armé directement (+6,25 µs à 4 MHz) reste **non expliqué**, il est d'environ 3 µs. (2) Le jitter de 0,29 à 0,31 µs **n'était pas un effet de l'instrument** : il reste de 0,29 µs avec un pas six fois plus fin. (3) Les latences sont réparties de façon à peu près uniforme sur 1 µs de large (écart-type 0,289 µs = 1/√12 µs, la valeur d'une loi uniforme de largeur 1 µs). Cela évoque une quantification à 1 µs quelque part dans la chaîne (base de temps de 1 MHz du moteur ou du RMT) ; **c'est une hypothèse, non vérifiée**. Les quatre mesures ci-dessus ont le même écart-type (0,288 à 0,290 µs), ce qui va dans le sens de cette hypothèse. **Page web rechargée pendant la capture** (PC connecté au point d'accès, 4 clients selon `GET_WIFI` ; Wi-Fi actif `--shoot off` ; jonction repliée, flash comme jonction, 2 branches, surcharge par rapport aux 1000 µs) : pendant le train, 90 requêtes `GET /` en boucle (`curl`, une toutes les 0,2 s plus le temps de la réponse, 0,27 s mesuré sur une requête isolée), toutes répondues en 200 (90 sur 90). Le navigateur de l'utilisateur était aussi ouvert sur la page. N = 827, min +8,958 µs, p50 **+9,583 µs**, p95 +10,000 µs, max **+11,417 µs**, écart-type 0,302 µs, crête à crête 2,458 µs. Compteurs de perte à zéro. La médiane ne change pas (+9,583 µs, comme sans rechargement), mais la dispersion s'élargit un peu : max +11,4 µs contre +10,1 µs sans rechargement. Rien qui approche les +24 µs du chemin par le moteur ni les 101 µs du pire cas relevé à 4 MHz. Limites : une seule série, ce sont des requêtes `curl` répétées et non un rechargement complet de la page par un navigateur (ressources, scripts), et la corrélation entre une requête précise et une mesure précise n'a pas été faite. Trois captures précédentes ont échoué (arrêt de PulseView, capture vide) et sont écartées. **Flash armé seul avec la page rechargée** (`latency_bench.py --shoot off`, Wi-Fi actif, 4 clients, 1000 fronts à 10 ms, 40 requêtes `GET /` en 200 sur 40 pendant le train, même réserve sur `curl`) : N = 1000, min 5,542 µs, p50 **6,083 µs**, p95 6,542 µs, p99 6,583 µs, max **18,875 µs**, écart-type 0,499 µs. Deux mesures sortent de la bande de 5,5 à 6,6 µs : **18,87 µs** (4,07 s après le début de la capture) et 7,17 µs (10,18 s) ; les 998 autres sont entre 5,54 et 6,63 µs. Médiane identique à la mesure sans rechargement (6,083 µs). Compteurs de perte à zéro. La mesure à 18,9 µs est la plus grande vue à 24 MHz sur ce chemin, bien en dessous des 101 µs du pire cas à 4 MHz ; sa cause n'est pas connue et n'est pas reproduite (un seul cas sur 1000, non recherché).
  - *Causes probables des écarts non expliqués (lecture du code du 4 décembre 2026, **rien n'a été mesuré ni modifié**)* :
    - **Dispersion de 1 µs de large** (écart-type 0,289 µs) : le minuteur du moteur (`hal_esp32s3.c:256`) et le RMT (`:523`) comptent à 1 MHz, et la date du front est un compteur entier lu dans l'interruption d'entrée (`:1297`) : le front réel tombe n'importe où dans la microseconde. Chaque chemin n'a qu'une quantification, ce qui donne 1/√12 µs ; deux quantifications donneraient environ 0,41 µs. L'hypothèse est cohérente avec toutes les séries, mais pas vérifiée par une mesure interne. La réduire demanderait un minuteur plus rapide et une réécriture du moteur, qui raisonne en microsecondes entières.
    - **Écart d'environ 3 µs** entre la jonction repliée (+9,5 µs) et le `DELAY` → flash armé directement (+6 µs) : le flash armé directement laisse compter le délai au RMT, il ne paie que la latence d'entrée. La jonction repliée attend l'alarme du minuteur, et paie en plus la latence de l'alarme, la gestion d'interruption d'ESP-IDF (`gptimer.c:452-485` : capture du compteur, verrou, effacement) et une deuxième lecture du compteur dans `shots_fire_timer` (`hal_esp32s3.c:974`). L'ordre de grandeur correspond, pas le chiffre : non chiffré.
    - **Mesures isolées de 18,9 µs avec la page rechargée** (et, à 4 MHz, des pires cas jusqu'à 101 µs) : l'interruption d'entrée est de niveau 3, que les sections critiques de FreeRTOS masquent sur le même cœur. La tâche réseau `lwip` n'est pas épinglée (`CONFIG_LWIP_TCPIP_TASK_AFFINITY_NO_AFFINITY`) et peut donc tourner sur le cœur 1, celui du moteur, alors que le Wi-Fi est épinglé au cœur 0. Piste plausible, un cas sur 1000, non reproduit ni isolé. Une expérience peu coûteuse serait d'épingler cette tâche au cœur 0 (une ligne de configuration), puis de refaire la mesure avec la page rechargée ; non faite.
    - **Valeurs hors bande de la série à 4 branches** (+8,04 et +8,62 µs, +10,29 à +11,46 µs) : les deux plus basses ne peuvent pas venir d'un retard d'interruption ; elles sont proches du bruit de quantification. Pas de piste.
    - **Jugement (4 décembre 2026, décision de l'utilisateur après discussion)** : ces écarts sont de quelques microsecondes, très en dessous de la précision mécanique d'une vanne (millisecondes) et d'une impulsion de flash (100 µs et plus). Ils ne sont pas poursuivis : un instrument interne demanderait une modification du firmware, une nouvelle version, un flash et de nouvelles mesures, et pourrait changer les temps qu'il mesure. Le retard d'environ 11 µs par seconde d'une vanne lancée par le moteur (3/12/2026, non reproduit) est abandonné de la même façon.
  - **Dérive de l'horloge de la carte contre l'horloge du PC** (`clock_drift_bench.py`, 4 décembre 2026, firmware 0.3.14, programme `LOOP` → `DELAY` 2 s, journal vidé toutes les 0,06 à 0,14 s, un événement `node_exec` par seconde, 3602 événements sur 3598 s) : la carte a pris **999 994,0 µs par seconde du PC**, soit un écart de **−6,0 ppm** (la carte est plus lente), incertitude de la régression **±0,54 ppm** (1 sigma), bruit résiduel 33,5 ms (cohérent avec la datation à ±0,07 s au hasard par la lecture). Les deux moitiés de la mesure s'accordent : −7,05 ppm (±1,52) puis −6,42 ppm (±1,52). Température de la puce 34,8 à 35,8 °C pendant toute la mesure, compteurs de perte à zéro. L'ordre de grandeur est celui d'un quartz courant (quelques dizaines de ppm au plus), mais la valeur de la fiche technique du quartz n'a pas été consultée ici.
    - **Limites** : la référence est l'horloge du PC (`time.time()`), supposée synchronisée par NTP, ce qui n'a pas été vérifié ; `perf_counter()` et `time()` ont donné la même durée à 0,00 ppm près sur l'heure, ce qui ne prouve pas que le PC est juste. Une seule mesure d'une heure, à une seule température (environ 35 °C, Wi-Fi actif, pas de mode tir) : on ne sait rien de la dérive à d'autres températures ni du vieillissement. Le compteur 32 bits de la carte (71,6 min) n'a pas été dépassé ; le déroulement du compteur dans le script n'est donc pas testé. Les 43 ppm vus plus haut entre le générateur et l'analyseur ne se comparent pas à ce résultat : ce sont d'autres horloges.
    - **Ce que ça veut dire en pratique** : −6 ppm font 6 µs de décalage par seconde, soit environ 22 ms par heure de fonctionnement continu par rapport à une horloge exacte. Cela n'a pas d'effet entre les branches d'un même programme, qui partagent le même minuteur ; cela compte seulement pour un appareil externe synchronisé sur une autre horloge, sur une longue durée.
  - Toujours non mesuré : les autres flashs, la caméra, le PWM et le servo (sondes de l'analyseur à déplacer sur la carte), la consommation (la dérive d'horloge est mesurée contre le PC, voir ci-dessus, pas contre une référence étalonnée). Les captures à 1 G d'échantillons échouent parfois au démarrage (capture vide, `Can't save logic channel without data`) : vérifier que PulseView affiche « Stop » après le clic sur « Run ».
- `hardware_smoke_test.py` : 15 scénarios sur 15 réussis sur l'image corrigée.

Mode tir (`START` avec `"shoot_mode": "on"`, Wi-Fi coupé pendant toute la séquence, vérifié par `GET_WIFI` après chaque train), image corrigée, même montage :

| Mesure | N | Min | p50 | p99 | Max | Écart-type | Wi-Fi actif 0.3.11 (p50) | Mode tir 0.3.9 (p50) |
|---|---|---|---|---|---|---|---|---|
| Entrée 1 → Flash 1 (3 trains de 1000 à 100 Hz) | 2499 | 5,50 µs | 6,00 µs | 6,50 µs | 6,75 µs | 0,31 µs | 6,00 µs | 21,25 µs |
| Entrée 1 → `DELAY` 1 ms → Flash 1, en plus du délai | 854 | +5,50 µs | +6,12 µs | +6,75 µs | +6,75 µs | 0,31 µs | +6,25 µs | non mesuré |
| `DELAY` 1 ms → Flash 1, en parallèle de la vanne | 300 | +5,50 µs | +6,00 µs | +6,75 µs | +6,75 µs | 0,31 µs | +6,25 µs | non mesuré |
| `DELAY` 1 ms → ouverture de Vanne 1, en parallèle | 300 | +7,25 µs | +8,00 µs | +8,50 µs | +8,50 µs | 0,30 µs | +8,00 µs | non mesuré |
| durée ouverte de Vanne 1 (impulsion 5 ms) | 300 | 5 005,00 µs | 5 005,25 µs | 5 005,50 µs | 5 005,50 µs | 0,12 µs | 5 007,00 µs | non mesuré |

- **Aucune impulsion manquante ni en double**, largeur du flash 102,00 à 102,25 µs. Chaque capture de 12,5 s couvre 784 à 876 fronts d'un train.
- **Les tirs lancés depuis l'interruption ne dépendent plus du Wi-Fi** : mêmes chiffres avec et sans. La montée lente à 24-27 µs vue sur un train en mode tir 0.3.9 ne s'est pas reproduite (3 trains ici, 9 en 0.3.9).
- **Fermeture de la vanne** : 1,75 µs plus tôt qu'avec le Wi-Fi actif. Elle reste faite par la tâche moteur, qui serait un peu plus rapide sans Wi-Fi. Interprétation non vérifiée.
- Après `STOP`, le Wi-Fi est revenu avec ses 2 clients, puis `hardware_smoke_test.py` : 15 sur 15.


Sorties faites par la tâche moteur, image corrigée. Programme Entrée 1 → `MERGE` (Convergence) → `FLASH_TRIGGER` (Flash 1) et `VALVE` impulsion 5 ms (Vanne 1), un front toutes les 20 ms. La `Convergence` empêche le tir depuis l'interruption : les deux sorties sont faites par la tâche moteur, la vanne d'abord, puis le flash. « Page rechargée » : la page web de la carte rechargée plusieurs fois à la main sur un téléphone pendant une capture de 25 s.

| Mesure | Conditions | N | Min | p50 | p99 | Max | Écart-type | > 45 µs |
|---|---|---|---|---|---|---|---|---|
| Entrée → Flash 1 | mode tir | 446 | 37,00 µs | 37,75 µs | 49,25 µs | 84,25 µs | 2,77 µs | 10 |
| | Wi-Fi actif, 2 clients | 449 | 37,00 µs | 38,00 µs | 54,68 µs | 83,75 µs | 3,79 µs | 28 |
| | Wi-Fi actif, page rechargée | 1046 | 37,00 µs | 41,50 µs | 85,00 µs | 101,00 µs | 13,25 µs | 498 |
| Entrée → ouverture de Vanne 1 | mode tir | 446 | 25,00 µs | 25,25 µs | 36,25 µs | 46,50 µs | 1,86 µs | 1 |
| | Wi-Fi actif, 2 clients | 449 | 25,00 µs | 25,25 µs | 40,01 µs | 46,75 µs | 2,91 µs | 1 |
| | Wi-Fi actif, page rechargée | 1046 | 25,25 µs | 29,00 µs | 67,25 µs | 82,75 µs | 11,49 µs | 245 |
| durée ouverte de Vanne 1 | mode tir | 446 | 5 004,50 µs | 5 005,00 µs | 5 005,75 µs | 5 005,75 µs | 0,31 µs | — |
| | Wi-Fi actif, 2 clients | 449 | 5 005,00 µs | 5 006,75 µs | 5 007,50 µs | 5 007,50 µs | 0,35 µs | — |
| | Wi-Fi actif, page rechargée | 1046 | 5 005,00 µs | 5 007,00 µs | 5 008,39 µs | 5 012,75 µs | 0,56 µs | — |

Tir depuis l'interruption avec la page rechargée (Entrée 1 → Flash 1 direct, même procédure) :

| Mesure | N | Min | p50 | p99 | Max | Écart-type | > 15 µs |
|---|---|---|---|---|---|---|---|
| Entrée → Flash 1, Wi-Fi actif, page rechargée | 1023 | 5,25 µs | 6,00 µs | 7,39 µs | 27,75 µs | 1,11 µs | 3 |

- **Aucune impulsion manquante ni en double** sur ces quatre captures. Largeur du flash 102,00 à 102,25 µs.
- **Par la tâche moteur, environ 38 µs au lieu de 6 µs.** Le flash part environ 13 µs après la vanne : le moteur exécute les deux blocs l'un après l'autre.
- **La page rechargée retarde nettement les sorties faites par le moteur** : 48 % des flashs au-dessus de 45 µs, p99 de 85 µs contre 49,25 µs en mode tir.
- **Elle retarde aussi, rarement, le tir depuis l'interruption** : 3 tirs sur 1023 à 21,25, 25,25 et 27,75 µs, tous entre 7,3 et 11 s de capture. Sans rechargement, et en mode tir, le maximum reste 6,75 µs. Cause supposée : l'activité Wi-Fi retarde l'entrée dans l'interruption. Non vérifié.
- **Le maximum d'environ 84 µs, en mode tir comme avec le Wi-Fi, est le premier front du train.** Cause supposée : le code du moteur n'est pas encore dans le cache. Non vérifié.
- **En mode tir, un retard d'environ 49,5 µs revient une fois par seconde** (sur les 10 tirs au-dessus de 45 µs, tous sauf le premier front tombent à x,37 s). L'hypothèse notée d'abord ici, la lecture de la température, est fausse : voir les mesures complémentaires juste dessous.
**Retard d'une fois par seconde : mesures complémentaires (3 décembre 2026, 0.3.11, mode tir).** Sorties faites par le moteur (Entrée 1 → `MERGE` → sortie), un programme avec Flash 1 seul et le programme ci-dessus (Vanne 1 puis Flash 1) :

| Programme | Écart entre fronts | N | p50 | Max | Retard une fois par seconde |
|---|---|---|---|---|---|
| Flash 1 seul | 1 ms | 20 000 | 24,25 µs | 46,50 µs | non |
| Flash 1 seul | 5 ms | 1023 | 24,25 µs | 46,25 µs | non |
| Flash 1 seul | 20 ms | 1000 | 24,25 µs | 46,00 µs | non |
| Flash 1 seul | 100 ms | 200 | 24,25 µs | 46,75 µs | non |
| Vanne 1 puis Flash 1 | 20 ms | 446 | vanne 25,25 µs | vanne 46,50 µs | oui, la vanne monte environ 11 µs plus tard (36,25 µs) |

- **Le retard n'apparaît que quand le moteur lance une vanne**, et il se produit avant que la vanne monte. Le flash suit avec son écart habituel d'environ 13 µs. Avec Flash 1 seul, il n'apparaît à aucun écart entre fronts.
- **Ce n'est ni la température ni le cache vidé pendant le repos** : la médiane du flash seul reste 24,25 µs quel que soit l'écart entre fronts. Les 37,75 µs du tableau précédent viennent de l'ordre d'exécution (la vanne passe avant le flash).
- **Ce n'est pas `esp_timer_stop()`** dans `soft_pulse()`. Essai d'une 0.3.12 qui ne l'appelait que si une impulsion était en cours, 1060 fronts à 20 ms : vanne à 24,00 µs en médiane, mais toujours +11,5 µs une fois par seconde (à x,587 s), jusqu'à +22 µs entre 11,6 et 13,6 s. Essai annulé, firmware revenu à la 0.3.11.
- **Portée** : seules les vannes lancées par le moteur (après `Si`, `Logique`, `Convergence` ou une jonction). Une vanne lancée depuis l'interruption n'est pas touchée.
- **Cause : inconnue.** La trouver demande de mesurer sur la carte le temps passé dans chaque étape du moteur.

**Retard d'une fois par seconde : essai de reproduction, 0.3.11 puis 0.3.12 (4 décembre 2026, mode tir).** Banc `valve_bench.py` : `START` → `Boucle` → `INPUT` (Entrée 1, front montant) → `MERGE`, qui lance Vanne 1 (impulsion 5 ms) puis Flash 1 (100 µs) par la tâche moteur. Générateur `TRAIN 100 20000 1000 4` (un front toutes les 20 ms, 1000 fronts, 20 s), analyseur 4 MHz (±0,25 µs), délai entrée (front montant) → ouverture de la vanne (front descendant). Même montage, même programme, même mode pour les deux firmwares ; carte mise à jour entre les deux par USB.

| Firmware | N | p50 | p95 | p99 | Écart-type | Max | Fronts à plus de 5 µs au-dessus de la médiane |
|---|---|---|---|---|---|---|---|
| 0.3.11 | 1000 | 25,25 µs | 27,25 µs | 29,00 µs | 1,53 µs | 68,50 µs | 1 (le premier front) |
| 0.3.12 (IRAM étendu) | 1000 | 25,25 µs | 26,53 µs | 30,25 µs | 1,08 µs | 41,50 µs | 2 (le premier front, et un front à 30,50 µs, le n° 852) |

- **Le retard de +11 µs par seconde n'a pas été reproduit, même sur la 0.3.11.** Aucun front régulier ne s'écarte de la médiane. Cet essai ne dit donc rien sur l'effet du placement en IRAM : il n'y avait pas de retard à faire disparaître. Cela ne contredit pas les mesures du 3/12 (446 fronts, programme Vanne 1 puis Flash 1) : le programme et la durée d'impulsion de la vanne diffèrent peut-être, et un seul essai par firmware ne permet pas de conclure à une disparition.
- **Premier front après le START** : 68,50 µs en 0.3.11, 41,50 µs en 0.3.12. Une mesure chacune ; écart non attribué au changement d'IRAM.
- **Non mesuré** : un front par seconde, une capture plus longue que 20 s, le programme exact du 3/12.
- Captures conservées hors dépôt (dossier temporaire de la session) ; reproductibles avec `valve_bench.py --shoot on` et `analyse_sr.py … latence --ref D1 --ref-front mont --cible D3 --cible-front desc`.

- **Conclusion sur le mode tir** : inutile pour la médiane des tirs depuis l'interruption, il supprime leurs rares retards dus au Wi-Fi. Il reste nettement utile pour toute séquence qui passe par la tâche moteur.

- **Non mesuré sur la 0.3.11** : 8 ms et 50 ms sur l'image corrigée, flashs 2 à 4 et caméra, délai de plus de 3 s (repli sur l'alarme), `SET_TRIM` pendant un délai, sorties après `Si`/`Logique` (seule la `Convergence` a été mesurée), relais, PWM et servo, prise connectée en mode tir.

**Limites de ces mesures**

- **N ≥ 1000 n'est pas atteint partout.** L'analyseur s'arrête souvent de lui-même avant la fin de la capture, pour une raison inconnue. Les captures sont donc souvent plus courtes que prévu, et les trains de vanne ont été raccourcis pour tenir dedans.
- **Wi-Fi coupé : pas mesuré.** BLE : pas mesuré.
- **La précision de l'horloge de l'analyseur n'est pas connue.** Les parts proportionnelles (environ 70 à 80 millionièmes) ne peuvent donc être attribuées ni à la carte ni à l'instrument.
- **Temps mécanique d'ouverture et de fermeture d'une vraie vanne : pas mesuré.** Il demanderait un capteur sur l'eau, par exemple une barrière optique.
- **Pas encore mesurés :** les autres sorties (flashs 2 à 4, vannes 2 à 6) et deux vannes en parallèle. L'impulsion longue et le `STOP` pendant une impulsion n'ont été mesurés que sur Flash 1 avec la 0.3.7, une capture chacun.
- Les captures brutes (`.bin`, PulseView) et les scripts d'analyse sont restés sur la machine de mesure. Ils ne sont pas versionnés.

### 9.4.2 Température de la puce à 240 MHz (3 décembre 2026)

Relevé de la sonde de température interne de l'ESP32-S3 (champ `chip_temp_c` de `GET_STATUS`, firmware 0.3.9, processeur à 240 MHz), carte V3 dans son boîtier (conditions décrites par l'utilisateur), pièce à 21 °C, un relevé toutes les 10 s pendant 20 min (`firmware/hal/esp32s3/tools/thermal_test.py`). Dans les scénarios avec séquence, une impulsion de 100 µs toutes les 100 ms sur Flash 1 (rien n'y était branché).

| Scénario | Début | Fin | Min | Max | Médiane |
|---|---|---|---|---|---|
| Repos, Wi-Fi actif | 33,8 °C | 33,8 °C | 33,8 | 34,8 | 33,8 |
| Séquence en boucle, Wi-Fi actif | 33,8 °C | 33,8 °C | 33,8 | 34,8 | 33,8 |
| Séquence en boucle, mode tir (Wi-Fi coupé) | 33,8 °C | 23,8 °C | 23,8 | 33,8 | 24,8 |

- **Aucune montée sur 20 min** au repos comme en séquence, avec le Wi-Fi actif : la température reste à 33,8 °C (un seul pas à 34,8 °C).
- **Mode tir : la température baisse d'environ 9 °C** en 4 min (26,8 °C à 80 s, 24,8 °C à 240 s), puis reste à 24,8 °C ou 23,8 °C jusqu'à la fin. Dans ces relevés, la radio Wi-Fi pèse donc plus sur la température de la puce que la séquence à 240 MHz. Le chiffre ne dit pas laquelle des deux chaleurs vient du processeur seul.
- Chaque scénario n'a été relevé qu'une fois. L'ordre était : repos, séquence, mode tir ; la carte n'a pas été refroidie entre les deux premiers (elle était déjà à son niveau de repos).

**Limites**

- **C'est la température du silicium, pas celle du boîtier ni de l'air.** La sonde n'est pas étalonnée (quelques °C d'erreur possibles) et sa résolution est d'environ 1 °C. Seuls les écarts entre scénarios sont exploitables.
- **Pas de comparaison à 160 MHz :** on ne peut pas dire ce que coûtent les 80 MHz de plus. Ce relevé ne montre qu'une température stable, pas une marge.
- **Consommation non mesurée** : elle demande un testeur USB ou un multimètre.
- Charge testée : une impulsion toutes les 100 ms. Une séquence plus dense, des sorties de forte charge (vannes) ou une température ambiante plus élevée n'ont pas été essayées.

## 9.5 Critère de sortie de Phase 7

La Phase 7 n'est considérée validée que lorsque :

1. chaque ligne du tableau §9.4 est remplie avec des mesures réelles et reproductibles ;
2. les résultats sont reportés dans [07-timing-esp32s3.md](07-timing-esp32s3.md), en remplaçant les ⚠️ correspondants par les valeurs mesurées et leurs conditions ;
3. si un résultat mesuré est incompatible avec un besoin de l'application (ex. jitter trop grand pour la photographie de gouttes), l'architecture ([06](06-moteur-de-blocs.md)/[07](07-timing-esp32s3.md)) est révisée avant de poursuivre en Phase 8, plutôt que d'ignorer l'écart.
