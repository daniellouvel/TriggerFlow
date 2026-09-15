# 1. Architecture globale

## 1.1 Vision

TriggerFlow est un **automate événementiel temps réel programmable graphiquement**. Trois composants :

```mermaid
flowchart LR
    subgraph PC["PC — outil de conception"]
        GUI[Éditeur de blocs]
    end
    subgraph LINK["Liaison"]
        PROTO[Protocole PC ↔ ESP32]
    end
    subgraph MCU["ESP32-S3 — contrôleur autonome"]
        ENGINE[Moteur d'exécution temps réel]
        HAL[Hardware Abstraction Layer]
        PERIPH[GPIO / Timers / RMT / MCPWM / ADC]
    end
    GUI <--> PROTO
    PROTO <--> ENGINE
    ENGINE --> HAL --> PERIPH
```

Le PC **conçoit** le programme. L'ESP32-S3 **l'exécute**. Une fois le programme transféré et démarré, le PC peut être débranché : le contrôleur reste autonome (séquence stockée en mémoire non volatile, timing garanti par le matériel du chip).

## 1.2 Philosophie et principes directeurs

| Principe | Implication concrète |
|---|---|
| Open source, modulaire | Séparation stricte GUI / protocole / moteur / HAL (voir [02](02-architecture-logicielle.md)). Chaque bloc est un module indépendant. |
| Documenté et mesurable | Aucune valeur de timing n'est publiée sans être mesurée à l'oscilloscope/analyseur logique (voir [09](09-strategie-test-timing.md)). |
| Extensible | Catalogue de blocs ouvert : ajouter un bloc = ajouter un descripteur + un exécuteur, sans toucher au moteur. |
| Utilisable sans PC | Programme stocké en NVS/flash ; démarrage autonome au reset ou sur commande START locale (bouton physique optionnel). |
| Orienté temps réel | Aucune dépendance à l'horloge ou à l'ordonnanceur du PC pour l'exécution. Le PC ne fait que de la configuration. |
| Générique | Le vocabulaire "photogate", "flash", "vanne" désigne des **abstractions logicielles** au-dessus d'E/S génériques (voir [03](03-architecture-materielle.md) §3.3), pas des primitives câblées en dur. |

## 1.3 Non-objectifs

- Ce n'est **pas** un système temps réel dur au sens formel (pas de RTOS certifié, pas de preuve d'ordonnancabilité) : c'est un système temps réel *souple à garanties mesurées*, avec des marges documentées.
- Ce n'est **pas** un produit limité à la photographie de gouttes : cet usage est le cas d'usage de validation, pas une contrainte d'architecture.
- Le PC **n'est pas** dans la boucle d'exécution : toute fonction qui nécessiterait une latence PC→MCU pendant une séquence armée est hors scope (sauf mode "debug/monitor" explicitement non temps-critique).

## 1.4 Feuille de route par phases

Chaque phase doit être validée (revue + test) avant de passer à la suivante.

| Phase | Contenu | Sortie attendue |
|---|---|---|
| 1 | Architecture générale (ce document + docs 2-9) | Documents de conception validés |
| 2 | Moteur de blocs côté PC | Éditeur graphique fonctionnel, export JSON |
| 3 | Moteur d'exécution ESP32-S3 | Exécuteur de graphe headless, testable sans GUI |
| 4 | Protocole PC ↔ ESP32 | Upload/download/start/stop fonctionnels sur USB série |
| 5 | Test sur GPIO simples | LED + bouton pilotés par une séquence réelle |
| 6 | Timers matériels | DELAY/PULSE portés sur GPTimer/RMT (voir [07](07-timing-esp32s3.md)) |
| 7 | Mesure du jitter | Campagne de mesure oscilloscope/analyseur logique (voir [09](09-strategie-test-timing.md)) — **premières valeurs de précision réelles du projet** |
| 8 | Photogates | Capture d'entrée rapide, blocs WAIT INPUT/EDGE |
| 9 | Drivers MOSFET | Étage de puissance pour électrovannes (voir [03](03-architecture-materielle.md) §3.4) |
| 10 | Flash/caméra | Sorties isolées, blocs CAMERA TRIGGER / FLASH TRIGGER |
| 11 | PCB | Carte dédiée remplaçant le montage de développement |
| 12 | Boîtier | Intégration mécanique |

Ce document couvre la Phase 1. Les documents [02](02-architecture-logicielle.md) à [09](09-strategie-test-timing.md) détaillent les 10 livrables demandés pour cette phase.
