# TriggerFlow

**TriggerFlow** est un automate événementiel temps réel, programmable graphiquement par blocs, basé sur ESP32-S3. Le cas d'usage initial est la photographie haute vitesse (gouttes d'eau, déclenchement flash/caméra sur capteur), mais l'architecture est générique : entrées/sorties génériques, blocs de logique/temps/E-S extensibles, exécution autonome sans PC.

Principe : on programme un graphe de blocs sur PC (type éditeur de flux), on le transfère à l'ESP32-S3, puis le contrôleur exécute la séquence **seul**, avec les timings garantis par les périphériques matériels du chip (timers, RMT, MCPWM, GPIO), jamais par l'OS du PC.

## État du projet

- **Phase 1 — Architecture** : terminée (les 10 documents ci-dessous).
- **Phase 2 — Éditeur de blocs PC** : fonctionnel dans [pc-editor/](pc-editor/) (React + React Flow) — canevas vertical, palette, propriétés, ajout/suppression de branches et de liaisons, menu contextuel, validation de graphe (inaccessibilité + cycles non voulus). Voir [pc-editor/README.md](pc-editor/README.md).
- **Phase 3 — Moteur d'exécution ESP32** : scheduler implémenté et testé (headless, sans matériel) dans [firmware/](firmware/) — voir [firmware/README.md](firmware/README.md).
- **Phase 4 — Protocole PC ↔ ESP32-S3** : trames binaires, tokenizer JSON, compilateur programme JSON→IR, dispatch de commandes — implémentés et testés des deux côtés (firmware en C, éditeur en TypeScript, même format binaire vérifié par le même vecteur CRC16). Voir [firmware/protocol/README.md](firmware/protocol/README.md).
- **Portage matériel `hal/esp32s3/` (Phase 6, en avance sur le calendrier)** : le firmware tourne sur la carte de référence ESP32-S3-DevKitC-1 (premier démarrage le 2026-09-17) et sur la carte V3 (`hardware/`). Les deux moitiés du transport — USB CDC côté firmware, Web Serial côté éditeur — ont été essayées de bout en bout par un vrai câble, depuis l'éditeur et depuis `firmware/hal/esp32s3/tools/hardware_smoke_test.py`. Version actuelle du firmware : 0.3.14 (voir [firmware/CHANGELOG.md](firmware/CHANGELOG.md)). Le flash part directement depuis l'interruption d'entrée, et un délai fixe placé entre l'entrée et le flash est compté par le matériel (RMT). Le mode tir coupe le Wi-Fi pendant la séquence ; il se règle sur le bloc Départ.
- **Mesure du timing (Phase 7, commencée)** : mesures à l'analyseur logique sur la carte V3, consignées dans [docs/09-strategie-test-timing.md](docs/09-strategie-test-timing.md). Avec les firmwares 0.3.11 à 0.3.14 :
  - entrée → flash : 6,00 µs en médiane, 6,75 µs au maximum (0.3.11) ; le premier front après une PAUSE/RESUME est aussi à 6,00 µs depuis la 0.3.13 (24,13 µs avant) ;
  - entrée → délai → flash : délai + environ 6 µs ;
  - sortie après une jonction de délais (barrière ou `Convergence`) : surcharge de 7,75 à 9,25 µs en médiane depuis la 0.3.14, contre 24 à 28 µs avant ;
  - sorties lancées par le moteur après `Si` ou `Logique` : environ 25 µs (non remesurées avec la 0.3.14) ;
  - une vanne lancée par le moteur a pris environ 11 µs de retard une fois par seconde le 3/12/2026, cause inconnue ; non retrouvé le 4/12/2026 sur 1000 fronts (§9.4.1).

  La température de la puce à 240 MHz a été relevée avec la sonde interne : stable à 33,8 °C avec le Wi-Fi actif, environ 24 °C en mode tir (§9.4.2).

  Pas encore mesurés :
  - la dérive de l'horloge sur les longs délais (ppm) ;
  - les flashs 2 à 4, les vannes 2 à 6 et la caméra ;
  - la consommation.

## Documents de conception (Phase 1)

| # | Document | Contenu |
|---|----------|---------|
| 1 | [docs/01-architecture-globale.md](docs/01-architecture-globale.md) | Vision, philosophie, non-objectifs, feuille de route par phases |
| 2 | [docs/02-architecture-logicielle.md](docs/02-architecture-logicielle.md) | Couches logicielles, répartition des cœurs, flux de données |
| 3 | [docs/03-architecture-materielle.md](docs/03-architecture-materielle.md) | Architecture matérielle de référence, liste des E/S, sécurité électrique |
| 4 | [docs/04-protocole-communication.md](docs/04-protocole-communication.md) | Protocole PC ↔ ESP32-S3 |
| 5 | [docs/05-format-programme.md](docs/05-format-programme.md) | Format de programme (JSON versionné + représentation interne) |
| 6 | [docs/06-moteur-de-blocs.md](docs/06-moteur-de-blocs.md) | Architecture de l'éditeur de blocs (PC) et du moteur d'exécution (ESP32) |
| 7 | [docs/07-timing-esp32s3.md](docs/07-timing-esp32s3.md) | Choix des timers/périphériques ESP32-S3, sourcé Espressif |
| 8 | [docs/08-synchronisation.md](docs/08-synchronisation.md) | Stratégie de synchronisation temps réel |
| 9 | [docs/09-strategie-test-timing.md](docs/09-strategie-test-timing.md) | Protocole de mesure du timing réel (oscilloscope / analyseur logique) |
| 10 | [docs/10-internationalisation.md](docs/10-internationalisation.md) | Stratégie i18n : français prioritaire aujourd'hui, code prêt pour le multilangue |

## Référence (post-implémentation)

- [docs/11-reference-blocs.md](docs/11-reference-blocs.md) — ce que fait réellement chaque bloc du catalogue (pas seulement ce que son nom suggère), écrit et vérifié contre le code le 2026-09-17 : familles de blocs strictement identiques, blocs retirés parce que redondants, limites réelles (canaux/nœuds/branches).
- [docs/12-procedure-test-manuel.md](docs/12-procedure-test-manuel.md) — procédure à suivre au banc pour passer les 21 blocs en revue sur la carte de développement, avec des LED et des boutons câblés à la main : correspondance canal → broche (le principal piège), sécurité électrique, limites à ne pas confondre avec un bug.

## Maquette de l'éditeur (aperçu visuel)

[docs/mockups/block-editor-preview.html](docs/mockups/block-editor-preview.html) — maquette statique/interactive de ce à quoi pourrait ressembler l'éditeur de blocs PC (canevas de graphe, panneau de propriétés, moniteur E/S, journal d'exécution), câblée sur l'exemple deux-vannes de [03-architecture-materielle.md](docs/03-architecture-materielle.md). Non connectée à un vrai contrôleur — sert à discuter la mise en page avant la Phase 2. À vérifier à chaque itération : l'ajout de branches parallèles doit rester une action visible et facile dans l'éditeur (pas seulement une capacité du format JSON, voir [05-format-programme.md](docs/05-format-programme.md#52-le-graphe-est-un-graphe-orienté-pas-une-séquence)).

**Important** : le document [07-timing-esp32s3.md](docs/07-timing-esp32s3.md) décrit les *capacités documentées* des périphériques ESP32-S3 (avec sources). Aucune valeur de précision, jitter ou latence n'y est affirmée sans mesure — ces chiffres réels seront renseignés dans [09-strategie-test-timing.md](docs/09-strategie-test-timing.md) lors de la Phase 7.

## Méthode de développement

Voir [docs/01-architecture-globale.md](docs/01-architecture-globale.md#feuille-de-route-par-phases) pour le détail des 12 phases (architecture → moteur PC → moteur ESP32 → protocole → GPIO → timers matériels → mesure jitter → photogates → drivers MOSFET → flash/caméra → PCB → boîtier), chaque phase devant être validée avant la suivante.
