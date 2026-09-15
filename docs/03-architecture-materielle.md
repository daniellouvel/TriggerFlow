# 3. Architecture matérielle & liste des E/S

## 3.1 Architecture de référence

```mermaid
flowchart TB
    MCU["ESP32-S3<br/>(module type ESP32-S3-WROOM ou DevKit)"]
    subgraph IN["Étage d'entrée"]
        IN_DIG["Entrées numériques (opto/level-shift)"]
        IN_AN["Entrées analogiques (protection + filtrage)"]
        IN_FAST["Entrées rapides (photogate, piézo) — GPIO dédié / capture matérielle"]
        IN_TRIG["Entrées trigger externes (isolées)"]
    end
    subgraph OUT["Étage de sortie"]
        OUT_DIG["Sorties numériques génériques"]
        OUT_MOS["Sorties MOSFET (électrovannes/solénoïdes)"]
        OUT_CAM["Sortie caméra (isolée)"]
        OUT_FLASH["Sortie flash (isolée)"]
        OUT_AUX["Sorties auxiliaires"]
    end
    IN_DIG --> MCU
    IN_AN --> MCU
    IN_FAST --> MCU
    IN_TRIG --> MCU
    MCU --> OUT_DIG
    MCU --> OUT_MOS
    MCU --> OUT_CAM
    MCU --> OUT_FLASH
    MCU --> OUT_AUX
    PSU_LOGIC["Alim logique 5V/3.3V"] --> MCU
    PSU_LOAD["Alim charges (12/24V, séparée)"] --> OUT_MOS
```

Le nombre exact de canaux est **configurable** — la liste ci-dessous est la configuration de référence pour le développement (Phases 5-10), pas une limite architecturale. La HAL (voir [02](02-architecture-logicielle.md) §2.1) expose un nombre de canaux déclaré au runtime, lu par le GUI via `GET_INFO` (voir [04](04-protocole-communication.md)).

## 3.2 Liste des E/S de référence

| Catégorie | Quantité de référence | Périphérique ESP32-S3 candidat | Voir |
|---|---|---|---|
| Entrées numériques génériques | 8 | GPIO + interruption sur front | [07](07-timing-esp32s3.md) §7.5 |
| Entrées analogiques | 4 | ADC1/ADC2 12 bits (20 canaux dispo au total sur le chip) | [07](07-timing-esp32s3.md) §7.6 |
| Entrées rapides dédiées (photogate) | ≥2 | GPIO + module de capture MCPWM, ou RMT en réception | [07](07-timing-esp32s3.md) §7.3/§7.4 |
| Entrée piézo | 1 | ADC (seuil logiciel) ou comparateur externe → GPIO | [07](07-timing-esp32s3.md) §7.6 |
| Entrées trigger externes | ≥2 | GPIO isolé (opto) | [07](07-timing-esp32s3.md) §7.5 |
| Sorties numériques génériques | 8 | GPIO | [07](07-timing-esp32s3.md) §7.5 |
| Sorties MOSFET (vannes/solénoïdes) | ≥4 | GPIO → driver → MOSFET (§3.4 ci-dessous) | — |
| Sortie caméra | 1 | GPIO isolé, ou RMT pour impulsion calibrée | [07](07-timing-esp32s3.md) §7.4 |
| Sortie flash | 1 | GPIO isolé, ou RMT/MCPWM pour largeur d'impulsion précise | [07](07-timing-esp32s3.md) §7.3/§7.4 |
| Sorties auxiliaires | configurable | GPIO | — |

Ces "photogate", "flash", "caméra", "vanne" sont des **noms de blocs logiciels** (§3.3) — électriquement, tout est soit une entrée numérique/analogique générique, soit une sortie numérique/MOSFET générique.

## 3.3 Blocs spécialisés = abstraction sur E/S génériques

```mermaid
flowchart LR
    subgraph Logiciel["Blocs spécialisés (moteur de blocs)"]
        CAM[CAMERA TRIGGER]
        FLASH[FLASH TRIGGER]
        VALVE[VALVE]
        LASER[LASER]
        SOLENOID[SOLENOID]
        STROBE[STROBE]
    end
    subgraph HAL["HAL — E/S génériques"]
        DO[DIGITAL OUTPUT #n]
        PO[PULSE OUTPUT #n]
    end
    CAM --> PO
    FLASH --> PO
    VALVE --> DO
    LASER --> DO
    SOLENOID --> DO
    STROBE --> PO
```

Chaque bloc spécialisé est configuré par l'utilisateur avec : le canal physique cible, la polarité (actif haut/bas), et les paramètres propres au bloc (ex. durée d'impulsion pour FLASH). Le moteur les traduit en appels HAL génériques. Ajouter un nouveau bloc spécialisé (ex. "IGNITER") ne nécessite aucune modification de la HAL.

## 3.4 Sécurité électrique

Règle absolue : **aucune tension externe dangereuse n'est connectée directement à un GPIO de l'ESP32-S3.**

### Chaîne de sortie vers charge inductive (électrovanne/solénoïde)

```mermaid
flowchart LR
    GPIO["GPIO ESP32-S3<br/>(3.3V logique)"] --> DRV["Driver / gate driver<br/>(isolation logique)"]
    DRV --> MOS["MOSFET puissance<br/>+ diode de roue libre"]
    MOS --> LOAD["Électrovanne / solénoïde"]
    PSU["Alimentation charge<br/>(12V/24V, séparée de la logique)"] --> LOAD
    LOAD --> MOS
    MOS --> GND_P["Masse puissance"]
    GND_P -.point unique.-> GND_L["Masse logique"]
```

Points de conception à traiter en Phase 9 :

- **Diode de roue libre** en antiparallèle sur toute charge inductive, pour absorber la surtension à la coupure.
- **Protection contre les transitoires** (TVS/varistance) côté alimentation de puissance.
- **Alimentation séparée** pour les charges (12/24 V) et la logique (3.3/5 V), avec régulation dédiée.
- **Étude de masse** : masse de puissance et masse logique reliées en un point unique, retours de courant de charge ne traversant jamais un chemin de signal logique.
- **Isolation optique ou par driver isolé** recommandée entre GPIO et étage MOSFET dès que la charge dépasse quelques centaines de mA ou est inductive.

### Sorties flash / caméra

Ces sorties pilotent souvent un appareil externe dont la référence de masse et la tension ne sont pas garanties par le concepteur du contrôleur. Isolation recommandée (opto-coupleur rapide ou relais statique) dès que :

- l'appareil externe n'a pas de datasheet garantissant une entrée compatible 3.3V/GPIO-safe ;
- il existe un risque de boucle de masse avec un flash de studio (souvent alimenté secteur).

Ce point sera validé électriquement en Phase 10, avec mesure de la latence introduite par l'isolation (voir [09](09-strategie-test-timing.md)).
