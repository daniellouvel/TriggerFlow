# 6. Architecture du moteur de blocs

## 6.1 Côté PC : éditeur

Fonctions requises (§8 de la demande) : glisser-déposer, connexions, zoom, déplacement, sélection multiple, duplication, suppression, undo/redo, panneau de configuration par bloc.

Modèle de données de l'éditeur = **exactement** le schéma JSON de [05](05-format-programme.md) (pas de modèle interne divergent à synchroniser) :

- chaque nœud du canvas ↔ un objet `nodes[]` ;
- chaque connexion visuelle ↔ un objet `connections[]` ;
- undo/redo = pile d'opérations sur ce même modèle (pattern command).

Validations en édition (avant même upload) :

- détection de port d'entrée déjà connecté (sauf jonctions explicites) ;
- détection de nœuds inaccessibles depuis `START` ;
- détection de cycle **non explicitement voulu** (un cycle est légitime seulement via un bloc `LOOP` explicite — un cycle "accidentel" entre blocs de flux normal est une erreur) ;
- type-checking des paramètres selon le schéma du bloc (§6.4).

Recommandation d'implémentation (à valider en Phase 2, ouverte) : application desktop (Electron ou Tauri) + framework de graphe de nœuds existant (ex. React Flow) pour ne pas réinventer le rendu de canvas — décision non structurante pour le reste de l'architecture, le moteur ESP32 n'en dépend pas.

## 6.2 Côté ESP32 : moteur d'exécution

### Pourquoi pas "une tâche FreeRTOS par branche"

Créer une tâche RTOS par branche parallèle est la solution naïve, mais :

- coût mémoire par tâche (pile dédiée) alors que le nombre de branches est dicté par le graphe utilisateur (potentiellement des dizaines) ;
- ordonnancement préemptif standard = jitter difficile à borner et à mesurer proprement.

### Modèle retenu : scheduler coopératif à contextes d'exécution

Chaque branche active du graphe est un **contexte d'exécution léger** (pas une tâche OS) :

```c
struct ExecContext {
    uint16_t node_index;      // position dans le graphe compilé
    uint32_t wait_until_tick; // pour les nœuds temporels
    uint8_t  state;           // RUNNING / WAITING_TIMER / WAITING_INPUT / WAITING_JOIN
    // pas d'allocation dynamique : pool statique dimensionné à la compilation (voir 05 §5.4)
};
```

Le scheduler ne "tourne" pas en boucle active (pas de busy-wait) : il est **réveillé par interruption** —

- une alarme GPTimer expire → les contextes en `WAITING_TIMER` concernés avancent ;
- un front GPIO/capture matérielle survient → les contextes en `WAITING_INPUT` concernés avancent ;
- une jonction reçoit sa dernière branche → le contexte en `WAITING_JOIN` avance.

```mermaid
stateDiagram-v2
    [*] --> RUNNING
    RUNNING --> WAITING_TIMER: bloc DELAY/TIMER
    RUNNING --> WAITING_INPUT: bloc WAIT_INPUT/PHOTOGATE
    RUNNING --> WAITING_JOIN: convergence de branches
    RUNNING --> DONE: bloc END atteint
    WAITING_TIMER --> RUNNING: IRQ timer
    WAITING_INPUT --> RUNNING: IRQ GPIO/capture
    WAITING_JOIN --> RUNNING: dernière branche arrivée
```

### Principe "armer et laisser faire le matériel"

Pour toute action **temporellement critique** (durée d'une impulsion FLASH, largeur PWM), le scheduler logiciel ne doit **pas** être dans la boucle de timing fine. Il **arme** un périphérique matériel autonome (RMT/MCPWM/GPTimer, voir [07](07-timing-esp32s3.md)) qui exécute la temporisation/l'impulsion sans intervention CPU, puis génère une IRQ de fin. Le rôle du logiciel se limite à :

1. déclencher l'armement au bon instant (précision = celle du scheduler) ;
2. réagir à la fin (précision = celle du périphérique matériel, pas du logiciel).

Ce découpage est ce qui permet de tenir la promesse "le PC ne génère jamais le timing" **et**, plus subtilement, "le logiciel du scheduler ne génère pas non plus le timing fin" — seul le matériel le fait.

## 6.3 Sémantique d'exécution par catégorie de bloc

| Catégorie | Implémentation | Dépendance matérielle |
|---|---|---|
| Contrôle (START/END/LOOP/VARIABLE/IF/COMPARE/LOGIC/NOT/MERGE) | Pur logiciel, résolu en un pas de scheduler (pas d'attente matérielle) | Aucune |
| Temporel (DELAY — seul bloc temporel restant depuis le retrait de TIMER/PULSE/TIMEOUT, doublons) | Armement GPTimer ou RMT, contexte en `WAITING_TIMER` | GPTimer / RMT (voir [07](07-timing-esp32s3.md) §7.2/§7.3) |
| Entrée (DIGITAL/ANALOG/EDGE/PHOTOGATE/PIEZO/TRIGGER) | ISR GPIO ou capture matérielle, contexte en `WAITING_INPUT` | GPIO / MCPWM-capture / ADC (voir [07](07-timing-esp32s3.md) §7.5/§7.6) |
| Sortie (DIGITAL/PULSE/PWM) | Écriture GPIO directe ou séquence RMT/MCPWM | GPIO / RMT / MCPWM |
| Spécialisés (CAMERA/FLASH/VALVE/LASER/SOLENOID/STROBE) | Traduits en bloc Sortie générique + paramètres (voir [03](03-architecture-materielle.md) §3.3) | Selon le bloc générique sous-jacent |

## 6.4 Catalogue de blocs = table de descripteurs, pas du code dispersé

Chaque type de bloc est déclaré une fois :

```c
typedef struct {
    const char *type_name;         // "DELAY", "FLASH_TRIGGER", ...
    ParamSchema param_schema;      // validation à la compilation
    ExecFn      exec;              // appelé quand le contexte atteint ce nœud
    OnEventFn   on_event;          // appelé sur IRQ pertinente (timer/GPIO) si applicable
} BlockDescriptor;
```

Ajouter un bloc = ajouter une entrée dans un tableau `BlockDescriptor[]`. Le scheduler (§6.2) et le compilateur JSON→IR ([05](05-format-programme.md) §5.4) ne connaissent jamais un type de bloc par son nom en dur — c'est ce qui garantit l'extensibilité demandée en §3 de la spécification.

## 6.5 Sémantique de PAUSE (cas non trivial)

`PAUSE` (commande protocole, [04](04-protocole-communication.md) §4.4) doit être défini précisément par catégorie de bloc, car un timer matériel armé ne se "pause" pas trivialement :

- Blocs logiciels (contrôle) : suspension immédiate du scheduler, triviale.
- Blocs temporels avec périphérique armé : deux options à trancher en Phase 6/8 selon le périphérique — (a) désarmer et mémoriser le temps restant, (b) laisser courir le timer matériel et ignorer son IRQ jusqu'à `RESUME` (dérive du timing après reprise). Le choix retenu doit être documenté ici une fois implémenté, avec ses conséquences sur la précision post-pause.
- Blocs de sortie déjà actifs (ex. vanne ouverte) : `PAUSE` ne doit **jamais** changer l'état physique d'une sortie de façon inattendue — l'état de repos sûr en cas de `STOP` (défini par le programme) est distinct de la sémantique de `PAUSE`.
