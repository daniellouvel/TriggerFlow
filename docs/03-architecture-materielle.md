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
| Sorties MOSFET (vannes/solénoïdes) | 6 | GPIO → driver → MOSFET (§3.4 ci-dessous) | — |
| Sortie caméra | 1 | GPIO isolé, ou RMT pour impulsion calibrée | [07](07-timing-esp32s3.md) §7.4 |
| Sortie flash | 4 | GPIO isolé, ou RMT/MCPWM pour largeur d'impulsion précise | [07](07-timing-esp32s3.md) §7.3/§7.4 |
| Sorties auxiliaires | configurable | GPIO | — |

Quantités de sorties MOSFET (6) et flash (4) révisées le 2026-09-16 d'après une revue des besoins réels en photographie de gouttes/haute vitesse (StopShot, dropController) : montages multi-vannes (collision à 2-3 gouttes, jusqu'à 6 vannes chez dropController) et éclairage multi-flash (2-3 flashes indépendants typiques, arrondi à 4 pour marge). Comme indiqué en 3.1, ceci reste la config de référence pour le développement, pas une limite architecturale.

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

## 3.5 Architecture modulaire mère/filles

Décidé le 2026-09-16 : le matériel se découpe en une **carte mère** (ESP32-S3, alimentations logique/charge séparées §3.4, et les E/S numériques génériques de la config de référence §3.2 — peu coûteuses, sans étage d'isolation spécifique) et des **cartes filles** portant chacune un étage électrique spécialisé : entrée rapide/photogate (Phase 8), sortie MOSFET vannes/solénoïdes (Phase 9), sortie flash/caméra isolée (Phase 10), entrée analogique si un filtrage dédié s'avère nécessaire.

```mermaid
flowchart TB
    subgraph MERE["Carte mère"]
        MCU["ESP32-S3"]
        PSU_L["Alim logique 3.3V/5V"]
        PSU_C["Alim charges 12/24V (séparée)"]
        IO_GEN["E/S numériques génériques (§3.2)"]
    end
    subgraph F1["Fille — photogate / entrée rapide"]
        direction TB
        F1C["Étage capture + protection"]
    end
    subgraph F2["Fille — sortie MOSFET"]
        direction TB
        F2C["Driver → MOSFET → roue libre (§3.4)"]
    end
    subgraph F3["Fille — flash/caméra isolé"]
        direction TB
        F3C["Opto-coupleur / relais statique"]
    end
    MCU --- F1C
    MCU --- F2C
    PSU_C --- F2C
    MCU --- F3C
```

Raisons de ce découpage :

- Les E/S numériques génériques ne varient pas selon l'usage et ne nécessitent pas d'isolation particulière : les garder sur la mère évite de payer un connecteur + PCB fille pour un circuit quasi trivial.
- Les étages spécialisés varient selon l'usage (quelle charge, quel capteur, quel appareil externe) et portent chacun leur propre chaîne d'isolation (§3.4) — jamais la mère. Ce découpage correspond directement aux phases 8/9/10 de la roadmap : chaque fille peut être conçue et validée phase par phase, sans reprendre la mère.
- C'est la traduction matérielle du principe déjà acté en §3.1 (nombre de canaux configurable, pas une limite architecturale) et en §3.3 (blocs spécialisés = abstraction logicielle sur E/S génériques) : une fille de plus n'implique aucune modification de la HAL, seulement un nouveau descripteur de canaux exposé via `GET_INFO`.

Connecteur mère↔fille : header/socket empilable 2,54 mm (type shield) pour une fille montée directement sur/près de la mère ; connecteur à détrompage et verrouillage + nappe pour une fille déportée dans le boîtier (ex. photogate positionné loin du bloc principal, avec juste son connecteur de sortie). Choix définitif du connecteur reporté à la Phase 11 (PCB) — non bloquant pour la conception actuelle, qui reste au stade réflexion/doc.

## 3.6 Allocation GPIO de la carte mère (config de référence)

Décidé le 2026-09-16, sur la base du module réellement commandé : **ESP32-S3-DevKitC-1** (WROOM-1-N16R8, 16 Mo flash + 8 Mo PSRAM octal). La mère est un carrier qui reçoit ce devkit via header femelle 1×22 ×2 ; 3V3/5V sont piqués directement sur ses pins déjà régulés (pas de LDO séparé sur la mère).

Sur les 45 GPIO du chip, seuls **19 sont utilisables sans contrepartie** sur ce devkit (GPIO1,2,4-18,21,47) — le reste est pris par le strapping boot (0,3,45,46), l'USB natif (19,20 — utilisé par `usb_transport.c`), la console UART0 (43,44), le bus PSRAM octal interne (26-32,35-37) ou la LED RGB embarquée (38/48 selon révision). Le groupe JTAG (39-42) est récupéré en renonçant au JTAG matériel sur la carte finale (debug via USB/log série uniquement).

| Pool | GPIO | Usage |
|---|---|---|
| Analogique dédié (ADC1) | GPIO1, 2, 4, 5 | 4 entrées analogiques génériques (§3.2) |
| Moteur pas-à-pas (STEP/DIR) | GPIO41, 42 | natif pour rester réactif — pas d'I2C, la précision du mouvement en dépend |
| Bus I2C | GPIO39 (SDA), 40 (SCL) | E/S numériques génériques (8 in + 8 out, via 2× MCP23017), ENABLE moteur, et toute extension future (plus d'expandeurs sur le même bus = plus de canaux, sans consommer de GPIO natif supplémentaire) |
| **Pool "fille" natif/réactif** | GPIO6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 21, 47 (15 broches) | voir ci-dessous |

Aucune fille n'est encore définie (photogate, MOSFET, flash/caméra, trigger externe, etc. restent à concevoir phase par phase — §3.5). Pour ne pas figer par avance combien de broches ira à quelle fille, le pool "fille" natif n'est **pas** découpé en connecteurs de taille fixe : il sort en une **barrette continue** (broches étiquetées individuellement + rails 3V3/GND logique/alim charge brute/GND puissance répétés à intervalles réguliers le long de la barrette). Une future fille se raccorde à autant de broches contiguës qu'elle a réellement besoin, décidé au moment de sa conception — chaque broche reste utilisée par une seule fille à la fois (jamais deux connecteurs reliés en parallèle sur le même GPIO, pour éviter tout conflit électrique si les deux étaient peuplés simultanément).

Le pool I2C suit la même logique côté "générique/non temps-critique" : pas de connecteur de secours pré-dimensionné, juste la possibilité d'ajouter un expandeur de plus sur le bus existant le jour où un besoin réel apparaît. Rappel : rien de temps-critique (photogate, sorties à impulsion précise, moteur) ne doit transiter par ce bus — seules les fonctions qui peuvent tolérer sa latence (E/S généraliste pilotées/lues sans contrainte de jitter documentée) en héritent.

## 3.7 Nomenclature de référence — carte mère

Consignée le 2026-09-16 pour saisie manuelle dans EasyEDA Pro (le pont MCP-EasyEDA n'est pas fonctionnel — cf. incompatibilité de protocole entre `easyeda-mcp-pro` et l'extension "Run API Gateway", celle-ci étant conçue pour le Bridge Server du Skill `easyeda-api` d'OpenCode, pas pour ce serveur MCP).

**Composants principaux**

| Réf. | Composant | Rôle |
|---|---|---|
| U1 | ESP32-S3-DevKitC-1 (déjà commandé) | MCU, enfiché via 2× header femelle 1×22, 2,54mm |
| U2, U3 | MCP23017 (expandeur I2C) | 8 entrées + 8 sorties génériques (U2), ENABLE moteur + réserve (U3) |
| U4 (support) | Driver pas-à-pas externe (A4988/DRV8825/TMC2209) | Pilotage moteur pas-à-pas |
| J1 | Bornier à vis 2 points | Alim charge 12/24V |
| F1 / D1 / D2 | Fusible PTC / diode Schottky / TVS | Protection alim charge |
| J2-J9, J10-J17 | Bornier à vis 2 points ×8 chacun | Entrées / sorties numériques génériques |
| J18-J21 | Bornier à vis 2 points ×4 | Entrées analogiques |
| R1-R8, R9-R16, D3-D18 | Résistances série + pull-down + clamp | Protection entrées/sorties numériques |
| R17-R20, C1-C4, D19-D26 | Filtre RC + clamp | Protection entrées analogiques |
| SW1, LED1 | Bouton reset externe, LED status | Divers |
| Barrette A / B | Headers longs | Pool fille natif / pool I2C générique (§3.6) |

**Table GPIO** (voir §3.6 pour le détail) : analogique GPIO1/2/4/5, STEP/DIR GPIO41/42, I2C SDA/SCL GPIO39/40, pool fille GPIO6-18/21/47 en barrette continue non pré-découpée.

**U2 (adresse I2C 0x20)** : GPA0-7 → 8 entrées génériques (via protection R/clamp), GPB0-7 → 8 sorties génériques.
**U3 (adresse I2C 0x21)** : GPA0 → ENABLE moteur, reste libre (réserve extensible).

Rails à répéter le long des barrettes A et B : 3V3, GND logique, alim charge brute (post-F1/D1/D2), GND puissance (jonction unique avec GND logique, §3.4).
