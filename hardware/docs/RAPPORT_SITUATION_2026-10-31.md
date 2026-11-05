# Rapport de situation TriggerFlow V3 (31/10/2026)

## En bref

La carte principale et les trois cartes filles sont dessinées, vérifiées et prêtes à commander. Les seuls points restants se règlent au moment du devis JLCPCB. Rien n'a encore été fabriqué ni mesuré. Le firmware existe (dépôt GitHub), tourne sur la carte de développement, mais ne connaît pas encore la carte V3.

Contrainte du projet : une seule fabrication est possible pour des raisons de budget. La carte V3 doit donc fonctionner du premier coup. Conséquences : fonctions gelées (plus aucun ajout matériel), vérification maximale avant commande, et tout ce qui peut l'être est corrigé par le firmware.

## 1. Carte principale (EasyEDA, carte « TriggerFlow_V3 », PCB « TriggerFlow »)

**Contenu :** ESP32-S3-WROOM-1-N16R8, 6 entrées capteur sur RJ45 (PGA MCP6S91, comparateur TLV3501, seuils MCP4728, code ID lu par ADS7828), 4 sorties flash et 1 sortie appareil photo (focus et déclencheur) isolées par optocoupleur, 6 sorties électrovanne avec fermeture rapide (TVS SMF9.0A en série avec la diode de roue libre), servo, relais, alimentation 12 V. 334 composants, 4 couches.

**Vérifications faites :**

- Audit complet du schéma le 30/10, bloc par bloc, contre les fiches techniques : MCU, entrées (les 6 voies comparées), flash et appareil photo, vannes, servo et relais, alimentation, polarité de toutes les diodes.
- Seconde revue indépendante le 31/10, ciblée sur les erreurs qui empêcheraient la carte de fonctionner : brochage de chaque circuit intégré, démarrage de l'ESP32, USB, chaîne 3V3_MCU au pire cas, optocoupleurs, connecteurs. Aucune erreur bloquante.
- ERC strict et DRC à zéro. Schéma et PCB synchronisés (contrôlé le 31/10).
- Contrôles mécaniques : antenne Wi-Fi dans l'encoche du bord, dépassement de l'USB-C, trous de fixation en NPTH, barrière d'isolation entre GND et VISO, largeur du tronc 12 V.
- BOM, CPL et aperçu de placement JLCPCB contrôlés. Devis indicatif du 30/10 : 221,10 $ de composants pour 3 cartes assemblées, hors PCB et frais.

**Mise à jour du 31/10 en fin de journée :** condensateur d'entrée C121 rapproché du LM2596 U121 (liaison d'environ 8 mm au lieu de 17), condensateurs C122 à C124 et résistance R121 réorganisés près de Q121. Une régression de la barrière d'isolation causée par ces modifications a été trouvée et corrigée (zone GND du dessus et 7 vias). Exports régénérés dans `fabrication_2026-10-31/` : c'est ce dossier qui sert à la commande ; `fabrication_2026-10-29_v3/` est périmé.

**Reste avant commande (au moment du devis) :**

- Revérifier dans l'aperçu de placement JLCPCB le sens de C121 (tourné) et la position de C139.

- Confirmer que JLCPCB accepte d'assembler les 25 pièces traversantes (RJ45, jacks, JST, prise DC, barrettes, B0505S, relais). Sinon, les souder à la main.
- Rails de bord éventuels demandés pour l'USB-C, proche du bord.
- Stock de R133 (3,9 kΩ) à revérifier au paiement.
- Commander directement depuis EasyEDA pour garder BOM, CPL et Gerber cohérents.
- Idée pour le budget : faire fabriquer 5 cartes et n'en faire assembler que 2, et ajouter quelques pièces de rechange au même colis.

**À mesurer sur le prototype** (liste complète dans `docs/TESTS_PROTOTYPE.md`) :

- Avant la première mise sous tension : continuité et courts-circuits, brochage réel des RJ45 et des jacks.
- 5V_MCU et 3V3_MCU pendant une émission Wi-Fi (pire cas calculé à 3,0 V, minimum de l'ESP32).
- Électrovanne réelle : inductance, résistance, courant, temps de fermeture avec et sans TVS. Si la TVS ne convient pas, un pont de soudure revient à la diode seule.
- Charge minimale du B0505S, test Wi-Fi, déclenchement des vrais flashs et appareils photo, latence de l'entrée capteur.

## 2. Cartes filles capteur

Trois cartes dédiées, une configuration chacune. Exports dans `fabrication_adaptateur_2026-10-30/`, `fabrication_photo_2026-10-30/` et `fabrication_audio_2026-10-30/` (Gerber, BOM, CPL, fichiers d'assemblage partiel JLCPCB). Tableaux de montage dans `docs/TABLEAUX_PCB6_ADAPTATEUR.html`, `docs/TABLEAUX_PCB7_PHOTO.html` et `docs/TABLEAUX_PCB8_AUDIO.html`. Fiche complète : `docs/MODULE_CAPTEUR_EASYEDA.md`.

| Carte | Usage | R1 (code ID) | Taille | État |
|---|---|---|---|---|
| Adaptateur (PCB6) | Module Arduino, contact sec, émetteur IR | selon le module | 30 x 29 mm (0603, taille commune) | Conforme |
| Photo (PCB7) | Photodiode BPW34 : laser, barrière IR, lumière | 220 Ω | 30 x 29 mm (0603, taille commune) | Sérigraphie corrigée le 31/10 |
| Audio (PCB8) | Micro ou piézo, avec enveloppe | 1,5 kΩ | 30 x 29 mm (0603, taille commune) | R12 reliée à VMID le 31/10 (défaut trouvé en simulation) |

Gerber relus le 31/10 (rendu local des couches). DRC à zéro sur les trois. Le connecteur RJ45 est conservé, conformément au gel des fonctions. Les anciennes cartes « CapteurVariantes » et « ModuleCapteur » sont supprimées d'EasyEDA ; l'ancienne carte universelle est archivée dans `docs/archive_universel/`.

**Reste :** valider les codes ID dans le firmware (220 Ω photo, 1,5 kΩ audio, valeurs de l'adaptateur) et chercher la référence LCSC de R1 pour les valeurs de l'adaptateur.

## 3. Adaptateur Safe-Sync

Conçu (carte « Safe-Sync », PCB3, voir `docs/SAFE_SYNC.md`) pour les anciens flashs dont la tension de synchro dépasse 24 V. Non prioritaire, à fabriquer plus tard si besoin.

## 4. Firmware (https://github.com/daniellouvel/TriggerFlow)

**État :** moteur d'exécution par blocs, protocole PC vers ESP32, éditeur graphique sur PC, 242 tests sur PC. Il tourne sur la carte de développement ESP32-S3-DevKitC-1. Les timings utilisent les périphériques matériels (GPTimer pour les délais, RMT pour les impulsions). L'architecture est bonne.

**Deux défauts trouvés à la relecture du 31/10, non corrigés :**

1. **Délai démarré trop tard :** le délai part de l'heure lue dans la tâche, pas de l'instant du front capteur. Ça ajoute du jitter (temps de réveil de la tâche). Correction : horodater dans l'interruption et calculer les échéances à partir de cet instant, puis enchaîner les délais depuis l'échéance précédente.
2. **Blocage probable après environ 71 minutes :** le temps est tronqué à 32 bits alors que le GPTimer compte sur 54 bits. Correction : temps en 64 bits ou comparaisons signées partout.

**À écrire pour la carte V3 :**

- HAL avec le brochage réel de la V3 (6 entrées, 4 flashs, appareil photo, 6 vannes, servo, relais).
- Reprogrammation unique de l'adresse du second MCP4728 (U113) en 0x61 par I2C logiciel et la broche LDAC (IO11), avant toute écriture de seuils.
- ADS7828 : référence interne allumée (PD1:PD0 = 11), lecture des codes ID au démarrage.
- Interruptions des comparateurs masquées tant que les seuils ne sont pas écrits.
- Détection de l'absence du +5V (lecture sur IO8) : dans ce cas, lignes I2C, SPI, LDAC et CS au repos.
- Limite configurable du nombre de vannes ouvertes en même temps ; durée maximale d'ouverture.
- Broche PWM du servo forcée à 0 quand le servo est coupé.

## 5. Points à écrire dans la notice

- Bloc secteur 12 V à centre positif : 8 A pour un usage sans limite, 6 A minimum avec la limite de vannes activée ; ne pas dépasser environ 13 V (bobine du relais, TVS d'entrée).
- Wi-Fi seulement avec le bloc 12 V branché (par l'USB seul, la tension du module peut être trop basse).
- Mesurer la tension de synchro de chaque flash avant branchement : au-delà de 24 V, passer par l'adaptateur Safe-Sync.
- Fiche jack mono sur la sortie appareil photo : focus court-circuité.
- Câble adaptateur pour le servo (XH 2,5 mm sur la carte, fiches de servo au pas de 2,54 mm).
- Câble croisé sur le connecteur UART J133.
- Fixation par vis et entretoises isolantes, boîtier isolant et aéré (module ESP32 limité à 65 °C).
- Câbles RJ45 marqués « capteur, pas Ethernet ».

## 6. Prochaines étapes, dans l'ordre

1. Refaire le devis JLCPCB depuis EasyEDA, régler les points du devis (pièces traversantes, rails de bord, stock de R133), puis commander la carte principale et les trois cartes filles.
2. Pendant la livraison : corriger les deux défauts du firmware et écrire le HAL de la carte V3.
3. À réception : tests sans tension, puis mise sous tension progressive, selon `docs/TESTS_PROTOTYPE.md`.
4. Mesures à l'oscilloscope : jitter capteur vers flash, fermeture des vannes, bruit sur les entrées.
5. Rédaction de la notice.

## Documents de référence

- `todo/CORRECTIONS.md` : journal détaillé de toutes les vérifications et modifications.
- `docs/TESTS_PROTOTYPE.md` : liste des contrôles à faire sur le prototype.
- `docs/MODULE_CAPTEUR_EASYEDA.md` : cartes filles.
- `docs/CONSO_CAPTEURS.md` : consommation des capteurs.
- `docs/MECANIQUE_BOITIER.md` : contraintes du boîtier et de l'antenne.
- `docs/SAFE_SYNC.md` : adaptateur pour anciens flashs.
