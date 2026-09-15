# 2. Architecture logicielle

## 2.1 Empilement des couches

```mermaid
flowchart TB
    A[PC GUI — éditeur de blocs] --> B[Protocole PC ↔ ESP32]
    B --> C["Représentation du programme (JSON graphe + IR compilée)"]
    C --> D["Moteur d'exécution ESP32 (scheduler événementiel)"]
    D --> E["Hardware Abstraction Layer (HAL)"]
    E --> F["GPIO / GPTimer / RMT / MCPWM / ADC"]
```

Règle de conception non négociable (cf. demande §14) : **le moteur d'exécution ne doit jamais dépendre du GUI**. Concrètement :

- Le moteur d'exécution (couche D) est une bibliothèque C/C++ headless, compilable et testable indépendamment de toute UI, avec ses propres tests unitaires (sur un runner PC via mock HAL, avant même le portage ESP32).
- La couche GUI ne connaît que le format JSON (couche C) et le protocole (couche B) — jamais l'implémentation interne du moteur.
- La couche HAL (E) est le seul point qui connaît les registres/périphériques réels ; le moteur (D) manipule des concepts génériques ("sortie logique N", "entrée logique N", "timer logique") mappés par la HAL sur le matériel réel décrit en [03](03-architecture-materielle.md).

## 2.2 Répartition entre les deux cœurs de l'ESP32-S3

L'ESP32-S3 est un dual-core Xtensa LX7 (PRO_CPU / APP_CPU). Répartition proposée (détaillée et justifiée dans [08-synchronisation.md](08-synchronisation.md)) :

| Cœur | Rôle | Tâches |
|---|---|---|
| Core 0 (PRO_CPU) | Communication, non temps-critique | Pile USB/série, parsing protocole, JSON, logs, (Wi-Fi/BLE si utilisés plus tard) |
| Core 1 (APP_CPU) | Exécution temps réel | Scheduler du moteur de blocs, ISR des timers/GPIO critiques, HAL |

Cette séparation évite qu'une activité de communication (parsing JSON, tampon USB, future pile Wi-Fi) vole des cycles CPU ou pollue le cache au moment où une séquence temporisée s'exécute.

## 2.3 Flux de données principaux

### Upload d'un programme

```mermaid
sequenceDiagram
    participant GUI as PC GUI
    participant PROTO as Protocole
    participant CORE0 as ESP32 Core0 (comms)
    participant CORE1 as ESP32 Core1 (moteur)
    participant NVS as Flash/NVS
    GUI->>PROTO: UPLOAD_PROGRAM (JSON graphe)
    PROTO->>CORE0: trame(s) reçues
    CORE0->>CORE0: validation + compilation JSON → IR
    CORE0->>NVS: écriture programme compilé
    CORE0->>PROTO: ACK / erreur de validation
    CORE0->>CORE1: notifie "nouveau programme prêt" (queue)
```

### Exécution autonome (PC déconnecté)

```mermaid
sequenceDiagram
    participant NVS as Flash/NVS
    participant CORE1 as Core1 — moteur
    participant HAL as HAL
    NVS->>CORE1: chargement IR au boot (ou sur START)
    CORE1->>CORE1: init scheduler (contextes d'exécution)
    CORE1->>HAL: armement timers / activation ISR
    loop Exécution événementielle
        HAL-->>CORE1: IRQ (timer expiré, front GPIO, capture)
        CORE1->>CORE1: avance le(s) contexte(s) concerné(s)
        CORE1->>HAL: nouvelle action matérielle (sortie, ré-armement)
    end
```

### Monitoring / debug (PC connecté, best-effort)

```mermaid
sequenceDiagram
    participant CORE1 as Core1 — moteur
    participant Q as Ring buffer événements
    participant CORE0 as Core0 — comms
    participant GUI as PC GUI
    CORE1->>Q: push événement horodaté (non bloquant)
    CORE0->>Q: pop (best effort, hors chemin critique)
    CORE0->>GUI: GET_LOG / flux d'événements
```

Point clé : la publication d'événements de debug vers le PC passe par un **ring buffer non bloquant**. Si le PC ne lit pas assez vite, le moteur temps réel n'attend jamais — au pire, des événements de debug les plus anciens sont écrasés. Le comportement de la séquence elle-même n'est jamais conditionné par la présence du PC.

## 2.4 Pourquoi une IR compilée plutôt qu'exécuter le JSON directement

Le JSON (voir [05](05-format-programme.md)) est le format d'édition — pratique pour le GUI, versionnable, lisible. Il est **volontairement inadapté à l'exécution temps réel** : parsing dynamique, allocations, recherche de nœuds par id. À l'upload, l'ESP32 compile ce graphe en une représentation interne (IR) :

- tableaux statiques de taille fixe (nœuds, arêtes, contextes d'exécution), alloués une fois ;
- aucune allocation dynamique pendant l'exécution d'une séquence ;
- accès direct par index plutôt que recherche par id.

Ce choix est détaillé dans [05-format-programme.md](05-format-programme.md) §5.4 et dans [06-moteur-de-blocs.md](06-moteur-de-blocs.md) §6.2.
