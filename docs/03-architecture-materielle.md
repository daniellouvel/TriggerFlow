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

**Révision du 2026-09-17** : après revue des besoins réels (§3.2, recherche StopShot/dropController), photogate, trigger externe, flash/caméra et vannes/MOSFET sont reclassés d'**"étage spécialisé futur en fille"** à **"fonction incontournable de la mère"** — voir §3.6. Raison : ce sont des fonctions quasi-certaines pour le cas d'usage de validation du projet (goutte d'eau + flash + caméra, §1.3), avec un circuit d'isolation déjà connu et fixe, contrairement à un vrai besoin encore indéterminé. Le principe de découpage mère/fille ci-dessus reste valide pour tout ce qui est *réellement* incertain (rien n'est encore défini derrière le pool fille natif et la réserve I2C, §3.6) — seule la limite entre "incontournable" et "à définir plus tard" a bougé.

**Section dépassée (2026-09-17, même jour)** : avec le passage en connecteurs RJ45 externes pour flash/caméra/photogate/trigger/micro (voir la note RJ45 en §3.6) et l'exposition directe du bus I2C via 2 jacks RJ45 (J32/J33), il ne reste plus aucun besoin "réellement incertain" en attente d'une carte fille — la réserve pour l'inconnu (I2C) est désormais un câble à brancher sur un jack déjà présent sur la mère, pas une carte à concevoir. **Le concept de carte fille est abandonné** : toute l'électronique (incontournables + réserve) vit sur la carte mère ; l'extensibilité passe uniquement par les jacks RJ45 (12 au total) et l'ajout d'expandeurs I2C sur le bus existant. Conservé ici pour l'historique de la décision, pas comme état actuel.

## 3.6 Allocation GPIO de la carte mère (config de référence)

Décidé le 2026-09-16, sur la base du module réellement commandé : **ESP32-S3-DevKitC-1** (WROOM-1-N16R8, 16 Mo flash + 8 Mo PSRAM octal). La mère est un carrier qui reçoit ce devkit via header femelle 1×22 ×2 ; 3V3/5V sont piqués directement sur ses pins déjà régulés (pas de LDO séparé sur la mère).

Sur les 45 GPIO du chip, seuls **19 sont utilisables sans contrepartie** sur ce devkit (GPIO1,2,4-18,21,47) — le reste est pris par le strapping boot (0,3,45,46), l'USB natif (19,20 — utilisé par `usb_transport.c`), la console UART0 (43,44), le bus PSRAM octal interne (26-32,35-37) ou la LED RGB embarquée (38/48 selon révision). Le groupe JTAG (39-42) est récupéré en renonçant au JTAG matériel sur la carte finale (debug via USB/log série uniquement).

| Pool | GPIO | Usage |
|---|---|---|
| Analogique générique (ADC1) | GPIO1, 2, 4 | 3 entrées analogiques génériques, sans usage prédéfini |
| Analogique micro/son dédié (ADC1) | GPIO5 | entrée analogique avec préampli + gain réglable (type StopShot), pas juste un filtre RC — un trigger son est indispensable, pas assez servi par un canal générique brut |
| Photogate laser | GPIO6, 7 | 2 entrées, comparateur rapide sur photodiode — incontournable (§3.5, révision 2026-09-17) |
| Trigger externe isolé | GPIO8, 9 | 2 entrées opto-isolées — incontournable |
| Flash + caméra | GPIO10, 11, 12, 13, 14 | 4 sorties flash + 1 sortie caméra, isolées, RMT/MCPWM pour largeur d'impulsion précise — incontournable |
| Vannes/MOSFET | GPIO15, 16, 17, 18, 21, 47 | 6 sorties — incontournable. Reste en GPIO natif (RMT/MCPWM), **pas** de shift register SPI : la précision relative entre vannes compte pour les montages multi-gouttes en collision (c'est la raison même des 6 canaux), un shift register piloté logiciel ajouterait un jitter de pilotage non mesuré pile sur ce chemin — rejeté le 2026-09-17. |
| Moteur pas-à-pas (STEP/DIR) | GPIO41, 42 | natif pour rester réactif — pas d'I2C, la précision du mouvement en dépend |
| Bus I2C | GPIO39 (SDA), 40 (SCL) | E/S numériques génériques (8 in + 8 out, via 2× MCP23017), ENABLE moteur, et toute extension future (plus d'expandeurs sur le même bus = plus de canaux, sans consommer de GPIO natif supplémentaire) |

**Budget final : 23/23 broches natives utilisées, zéro marge.** Stratégie de repli actée le 2026-09-17 si un besoin manque plus tard : récupérer une E/S numérique générique (I2C, U2) ou un des 3 canaux analogiques génériques restants, avec une petite adaptation côté capteur, plutôt que respin immédiat. Une vraie marge native (5 broches, GPIO33-37) existe si besoin — voir §3.8, réservée à la carte Phase 11.

Le pool I2C reste la seule extension possible pour de nouveaux besoins non temps-critiques : pas de connecteur de secours pré-dimensionné, juste la possibilité d'ajouter un expandeur de plus sur le bus existant le jour où un besoin réel apparaît. Rappel : rien de temps-critique (photogate, sorties à impulsion précise, moteur) ne doit transiter par ce bus — seules les fonctions qui peuvent tolérer sa latence en héritent.

**Connecteurs externes en RJ45 (8P8C)** — décidé le 2026-09-17. Flash (×4), caméra, photogate (×2), trigger externe (×2) et micro sortent en RJ45 plutôt qu'en bornier : câbles tout faits bon marché, clip de verrouillage (règle le risque de connexion desserrée déjà identifié), et 8 conducteurs qui laissent de la marge pour un capteur qui aurait besoin de plus qu'un simple signal+masse. Chaque sortie/entrée reste isolée en amont (opto-coupleur ou comparateur déjà sur la mère) avant d'atteindre le jack — le RJ45 ne porte donc qu'un signal bas niveau déjà isolé, jamais de puissance. Deux jacks RJ45 supplémentaires (J32, J33) exposent le bus I2C générique (même bus que U2/U3) à deux emplacements physiques différents, pour brancher un capteur I2C tout fait près de n'importe quel point du montage. **12 RJ45 au total.**

Deux exclusions volontaires : **vannes et moteur pas-à-pas restent sur leur connecteur dédié (bornier)** — le RJ45 n'est pas dimensionné pour du courant de puissance (solénoïde, bobines moteur), contrairement au flash/caméra/photogate/trigger/micro qui ne portent qu'un signal de commutation ou de mesure. Risque à traiter au silkscreen/étiquetage : un RJ45 ressemble à de l'Ethernet — marquer clairement chaque jack ("FLASH 1", "PHOTOGATE A", "I2C", jamais "LAN") pour éviter qu'un câble réseau ou l'inverse soit branché par erreur ; brochage volontairement différent du 10/100 Ethernet standard sur les mêmes paires recommandé.

Diagramme de blocs, budget GPIO visuel et schémas électroniques par circuit (symboles, valeurs de composants) : [docs/hardware/carte-mere-schema.html](hardware/carte-mere-schema.html) — à ouvrir dans un navigateur, sert de référence pour la saisie manuelle dans EasyEDA Pro tant que le pont MCP-EasyEDA n'est pas fonctionnel (§3.7).

## 3.7 Nomenclature de référence — carte mère

Consignée le 2026-09-16 pour saisie manuelle dans EasyEDA Pro (le pont MCP-EasyEDA n'est pas fonctionnel — cf. incompatibilité de protocole entre `easyeda-mcp-pro` et l'extension "Run API Gateway", celle-ci étant conçue pour le Bridge Server du Skill `easyeda-api` d'OpenCode, pas pour ce serveur MCP).

**Composants principaux**

| Réf. | Composant | Rôle |
|---|---|---|
| U1 | ESP32-S3-DevKitC-1 (déjà commandé) | MCU, enfiché via 2× header femelle 1×22, 2,54mm — voir §3.8 pour la bascule Phase 11 |
| U2, U3 | MCP23017 (expandeur I2C) | 8 entrées + 8 sorties génériques (U2), ENABLE moteur + réserve (U3) |
| U4 (support) | Driver pas-à-pas externe (A4988/DRV8825/TMC2209) | Pilotage moteur pas-à-pas |
| U5-U8 | Comparateur rapide + conditionnement photodiode | 2× entrées photogate laser (incontournable) |
| U9, U10 | Opto-coupleur | 2× entrées trigger externe isolées (incontournable) |
| U11-U15 | Opto-coupleur / relais statique | 4× sorties flash + 1× sortie caméra, isolées (incontournable) |
| Q1-Q6 + D27-D32 (roue libre) | Driver + MOSFET puissance | 6× sorties vannes/solénoïdes, alim charge séparée, isolation §3.4 (incontournable) |
| U16 | Préampli micro, gain réglable | Entrée son/trigger dédiée (GPIO5) |
| C5, C6 | 100nF céramique | Découplage VDD/GND de U2, U3 (au plus près de chaque CI) |
| C7 | 100nF céramique | Découplage logique de U4 (driver moteur) |
| C8 | 100µF électrolytique | Bulk sur VMOT/GND de U4, au plus près — absorbe les pics de commutation des bobines |
| C9-C12 | 100nF céramique | Découplage VDD/GND de U5-U8 (comparateurs photogate) |
| C13 | 100nF céramique | Découplage alimentation de U16 (préampli micro) |
| C14, C15 | 1µF céramique | Bulk apparié à C5, C6 (U2, U3) — filtrage basse fréquence en plus du 100nF haute fréquence |
| C16-C19 | 1µF céramique | Bulk apparié à C9-C12 (U5-U8) |
| C20 | 1µF céramique | Bulk apparié à C13 (U16) |
| C21 | 1µF céramique | Bulk apparié à C7 (logique U4) |
| C22 | 47µF céramique/tantale | Réservoir sur le rail 3V3 principal, à l'entrée sur la carte mère depuis les pins du DevKit — en plus des bulks locaux par CI |
| J1 | Bornier à vis 2 points | Alim charge 12/24V |
| F1 / D1 / D2 | Fusible PTC / diode Schottky / TVS | Protection alim charge |
| J2-J9, J10-J17 | Bornier à vis 2 points ×8 chacun | Entrées / sorties numériques génériques |
| J18-J20 | Bornier à vis 2 points ×3 | Entrées analogiques génériques (micro déplacé en RJ45, voir ci-dessous) |
| R1-R8, R9-R16, D3-D18 | Résistances série + pull-down + clamp | Protection entrées/sorties numériques |
| R17-R19, C1-C3, D19-D24 | Filtre RC + clamp | Protection des 3 entrées analogiques génériques |
| SW1, LED1 | Bouton reset externe, LED status | Divers |
| Barrette A / B | Headers longs | Pool I2C générique interne (§3.6) |
| J22-J25 | RJ45 (8P8C) | 4× sortie flash isolée |
| J26 | RJ45 (8P8C) | Sortie caméra isolée |
| J27, J28 | RJ45 (8P8C) | 2× entrée photogate laser |
| J29, J30 | RJ45 (8P8C) | 2× entrée trigger externe isolée |
| J31 | RJ45 (8P8C) | Entrée micro dédiée (préampli U16) |
| J32, J33 | RJ45 (8P8C) | Bus I2C externe, même bus que U2/U3, 2 emplacements physiques différents |

**Table GPIO** (voir §3.6 pour le détail) : analogique générique GPIO1/2/4, micro GPIO5, photogate GPIO6/7, trigger externe GPIO8/9, flash+caméra GPIO10-14, vannes GPIO15-18/21/47, STEP/DIR GPIO41/42, I2C SDA/SCL GPIO39/40. Budget natif plein (23/23) — plus de pool fille en barrette, tout est affecté (§3.6).

**U2 (adresse I2C 0x20)** : GPA0-7 → 8 entrées génériques (via protection R/clamp), GPB0-7 → 8 sorties génériques.
**U3 (adresse I2C 0x21)** : GPA0 → ENABLE moteur, reste libre (réserve extensible, seule marge restante).

Rails à répéter le long de la barrette I2C (B) : 3V3, GND logique. La barrette "fille" native (A) n'existe plus dans cette révision — tout le pool natif est affecté à une fonction incontournable (§3.6).

## 3.8 Bascule DevKitC-1 → module nu (Phase 11)

Décidé le 2026-09-17 : le DevKitC-1 reste la base de développement (Phases actuelles → 10). À la Phase 11 (carte PCB dédiée, qui par construction **remplace** le montage de développement — docs/01 §1.4), bascule prévue vers un module nu **ESP32-S3-WROOM-1 N8** (sans PSRAM) pour récupérer GPIO33-37 (5 broches, libérées par l'absence de PSRAM octal — GPIO26-32 restent réservés au bus flash quad dans les deux cas). Objectif : 5 broches de marge native réelle sur la carte finale, sans toucher à la précision d'aucune fonction existante.

Ce qui change à la transition (zone MCU seulement, cf. schéma de référence Espressif) : régulateur 5V→3V3 (LDO/buck), découplage du module, EN (reset, pull-up 10k + bouton + anti-rebond), IO0 (boot, pull-up 10k + bouton), USB-C natif câblé sur D+/D- avec résistances CC1/CC2 5,1k, empreinte SMD du module au lieu du footprint header 2×22. Tout le reste du schéma (protections E/S, I2C, analogique, moteur, vannes/flash/caméra/photogate/trigger, alim charge) est indépendant du choix de module et ne change pas.

Raison de reporter ce choix plutôt que de le faire maintenant : ce n'est pas de la procrastination — le faire à la Phase 11 signifie le faire une seule fois, une fois que tous les besoins réels sont validés par les tests des phases précédentes, plutôt que de risquer de le refaire une deuxième fois si un besoin change encore d'ici là.

## 3.9 Carte principale TriggerFlow V3 (réelle, 2026-11-01)

La carte réellement dessinée (projet EasyEDA `TriggerFlow_V3`, dépôt `daniellouvel/TriggerFlow-hard`, branche `master`) remplace les allocations théoriques des §3.6 à §3.8 pour tout ce qui touche au firmware. Module **ESP32-S3-WROOM-1-N16R8** soudé directement (U101), USB natif, six entrées capteur universelles sur RJ45, quatre flashs et l'appareil photo sur jacks, six vannes, un servo et un relais. Brochage lu dans la liste de connexions de la page MCU.

| Canal (nom dans le programme) | GPIO | Circuit |
|---|---|---|
| Entrée 1 à 6 | IO4, IO5, IO6, IO7, IO15, IO16 | sortie du comparateur TLV3501 de chaque entrée RJ45 (push-pull 3,3 V) |
| Flash 1 à 4 | IO42, IO41, IO40, IO39 | commande isolée du flash ; seules sorties qui prennent un canal RMT |
| Déclencheur | IO2 | déclencheur de l'appareil photo |
| Mise au point | IO1 | mise au point de l'appareil photo |
| Vanne 1 à 6 | IO48, IO47, IO21, IO14, IO13, IO12 | grille des MOSFET de vanne |
| Servo | IO38 | signal PWM vers le tampon 5 V SN74AHCT1G125 |
| Relais | MCP23017 GPA7 | commande du relais (AO3400A) ; écriture I2C d'environ 0,1 ms |
| Sortie réserve | MCP23017 GPB1 | sortie de réserve vers la barrette CN111 (1 kΩ série) |

Broches réservées, jamais pilotées comme canal : IO8 (mesure du +5V par pont diviseur), IO9 et IO10 (I2C : MCP23017, deux MCP4728, ADS7828), IO11 (LDAC du second MCP4728), IO17 et IO18 (SPI vers les six MCP6S91), IO19 et IO20 (USB), IO0, IO3, IO45, IO46 (strapping), IO35 à IO37 (PSRAM octal). Le relais et la coupure d'alimentation du servo sont sur le MCP23017.

Dans le firmware, la carte se choisit à la compilation (`CONFIG_TF_BOARD_TRIGGERFLOW_V3`, fichier `example_app/sdkconfig.board_v3`) ; la DevKitC-1 reste le choix par défaut tant que la carte n'existe pas. Sur la carte V3, un canal est relié à sa broche **par son nom** (`firmware/hal/esp32s3/board_pins.c`), et non plus par son ordre d'apparition dans le programme ; les listes de l'éditeur (`pc-editor/src/model/channelPools.ts`) utilisent les mêmes noms. L'ESP32-S3 n'a que quatre canaux RMT en émission : ils vont aux flashs ; les impulsions des vannes et de l'appareil photo se terminent par un `esp_timer` (aucune précision n'est annoncée avant mesure, voir docs/09).

### Puces de la carte V3 (`firmware/hal/esp32s3/board_v3.c`, 2026-11-01)

Toutes alimentées par le +3V3, qui n'existe qu'avec le +5V (entrée 12 V). Le firmware lit le +5V sur IO8 au démarrage puis toutes les secondes ; sans lui, les lignes I2C, SPI et LDAC restent en haute impédance (USB seul : programmation et journal uniquement). Quand le +5V arrive, les puces sont initialisées au repos : relais ouvert, servo hors tension, sorties de réserve et pull-up coupés.

| Puce | Adresse | Rôle |
|---|---|---|
| MCP23017 | I2C 0x20 | Par entrée, une paire entrelacée « sélection du MCP6S91, pull-up 4,7 kΩ » : entrées 1 à 3 sur GPB2/3, GPB4/5, GPB6/7 ; entrées 4 à 6 sur GPA0/1, GPA2/3, GPA4/5. GPA6 coupure du servo, GPA7 relais, GPB1 réserve, GPB0 libre. Référence : `TriggerFlow_V3/docs/BROCHAGE.md` du dépôt matériel |
| MCP4728 | I2C 0x60 | seuils des entrées 1 à 4 (LDAC à GND) |
| MCP4728 | I2C 0x61 | seuils des entrées 5 et 6 ; sort d'usine en 0x60, déplacé une fois par le firmware (commande « Write Address » synchronisée sur LDAC, IO11, en I2C logiciel) |
| ADS7828 | I2C 0x48 | tension d'identification de chaque entrée, référence interne 2,5 V |
| MCP6S91 ×6 | SPI (IO17, IO18) | gain de chaque entrée : 1, 2, 4, 5, 8, 10, 16 ou 32 |

L'alimentation du servo suit sa PWM : allumée quand la PWM « Servo » démarre, coupée quand elle s'arrête (y compris au STOP).

Chaque entrée est réglée automatiquement selon le capteur reconnu par sa résistance d'identification (tension = 3,3 V × R / (R + 10 kΩ)). Ces réglages sont des **points de départ à ajuster sur le premier prototype**, pas des valeurs mesurées :

| Capteur reconnu | Gain | Seuil | Pull-up |
|---|---|---|---|
| contact, PIR, module, module 2, micro module, Hall | 1 | 1650 mV | non |
| laser, barrière IR, lumière | 1 | 1650 mV | non |
| audio (micro), piézo | 1 | 2700 mV | non |
| aucun capteur, émetteur IR, code inconnu | 1 | 3300 mV (comparateur muet) | non |

La commande `GET_SENSORS` renvoie, pour chaque entrée, la tension d'identification, le capteur reconnu et les réglages appliqués (lecture en cache, mise à jour chaque seconde).

Le bloc Entrée de l'éditeur peut passer en réglage « Manuel » et imposer gain, seuil et tirage au + pour son entrée (docs/11 §11.4) ; `GET_SENSORS` indique alors `"manual":true`. Si le +5V disparaît pendant un programme, le firmware l'arrête comme un STOP (chaque sortie à son état de repos) puis passe l'état à `ERROR`, visible dans l'éditeur ; un nouveau START reste possible une fois le +5V revenu. Un START reste accepté sans +5V : les charges n'étant pas alimentées, rien ne bouge.

### Mesure du niveau d'une entrée (2026-11-02)

La carte ne lit pas le signal analogique d'une entrée : après le MCP6S91, il ne va qu'au TLV3501 (signal sur IN+, seuil sur IN-), et l'ESP32 ne voit que la sortie du comparateur. Pour aider à régler le seuil, le firmware retrouve le niveau en déplaçant le seuil :

- **`PROBE_INPUT`** cherche par dichotomie le niveau le plus haut puis le plus bas atteint par le signal, en regardant pendant 20 ms à chaque palier si le comparateur a été au-dessus ou en dessous (16 paliers en tout, environ 0,4 s, précision d'environ 13 mV, sous l'hystérésis de 48 mV du comparateur). Il faut un signal qui dure ou se répète : bruit ambiant, lumière ambiante, faisceau reçu ou coupé.
- **`WATCH_INPUT`** arme un compteur de fronts au seuil choisi, pour vérifier qu'un évènement bref (éclatement d'un ballon, goutte, claquement de mains) déclenche bien l'entrée.

Les fronts sont comptés par le périphérique PCNT de l'ESP32-S3, branché sur la broche de l'entrée par la matrice GPIO : l'interruption qu'un programme a pu y poser n'est pas touchée. Pendant un test, le seuil, le gain et le tirage de l'entrée sont ceux du test, prioritaires sur les réglages manuels et automatiques ; tout revient à la normale à la fin du test ou au START. Les deux commandes sont refusées pendant une séquence.

Dans l'éditeur, le panneau « Réglage du seuil » d'un bloc Entrée propose « Mesurer » (niveau mini et maxi en direct), « Seuil au-dessus du bruit » (son, piézo, lumière), « Niveau A / Niveau B / Seuil au milieu » (barrière laser ou IR : faisceau reçu puis coupé) et « Tester le déclenchement ». La marge au-dessus du bruit (au moins 100 mV, ou la moitié de l'amplitude du bruit) est un point de départ, et rien de tout cela n'a encore été vérifié sur la carte réelle.