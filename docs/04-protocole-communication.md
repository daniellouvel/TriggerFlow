# 4. Protocole de communication PC ↔ ESP32-S3

## 4.1 Transport

**Transport principal (Phase 4) : USB CDC (série virtuel)**, natif sur l'ESP32-S3 (contrôleur USB-OTG intégré, pas besoin de puce USB-série externe). Choisi parce que :

- disponible dès le premier prototype sans matériel supplémentaire ;
- pas de configuration réseau, pas de dépendance à un AP/routeur ;
- suffisant en débit pour l'upload de programme et le monitoring (les timings critiques ne transitent **jamais** par ce lien, cf. [01](01-architecture-globale.md) §1.3).

**Transports futurs (hors Phase 1-10, architecture ouverte)** : Wi-Fi (déjà présent sur le chip) et/ou BLE pourront être ajoutés comme transports additionnels pour le même protocole logique, sans changer le format des commandes — le protocole applicatif (§4.3) est indépendant du transport.

## 4.2 Principe de séparation critique

```mermaid
flowchart LR
    USB["Pile USB CDC<br/>(Core 0)"] --> PARSER["Parseur de trames"]
    PARSER --> QUEUE_IN["Queue commandes entrantes"]
    QUEUE_IN --> ENGINE["Moteur (Core 1)"]
    ENGINE --> QUEUE_OUT["Ring buffer événements<br/>(non bloquant)"]
    QUEUE_OUT --> PARSER
```

Le moteur d'exécution ne lit/écrit **jamais** directement sur l'USB. Toute commande transite par une queue ; toute donnée de monitoring transite par un ring buffer non bloquant (voir [02](02-architecture-logicielle.md) §2.3). Une commande lente ou un PC qui ne lit pas ses logs ne peut donc jamais introduire de latence dans l'exécution d'une séquence.

## 4.3 Format des trames

Deux besoins différents → deux encodages :

| Usage | Encodage | Justification |
|---|---|---|
| Commandes de contrôle, configuration, échanges non critiques (CONNECT, GET_INFO, START, STOP, upload/download de programme...) | **JSON**, trames délimitées | Lisible, facile à débugger, versionnable, suffisant car hors chemin temps réel |
| Flux d'événements de debug/monitoring haute fréquence (GET_LOG en continu, échantillonnage d'entrées) | **Binaire compact**, structure fixe | Éviter le coût CPU du JSON pour un flux qui peut être volumineux ; réduit le risque de saturer l'USB |

### Framing (les deux encodages)

Chaque trame est délimitée ainsi, pour permettre la resynchronisation après une erreur de transmission :

```
[STX 0x02][LEN u16 LE][TYPE u8][PAYLOAD ... LEN octets][CRC16 u16 LE][ETX 0x03]
```

- `TYPE` distingue trame JSON (`0x01`) vs trame binaire d'événement (`0x02`) vs ACK/NACK (`0x00`).
- `CRC16` protège contre la corruption sur liaison série (utile même sur USB : buffers, drivers). **Variante retenue (Phase 4)** : CRC-16/CCITT-FALSE (polynôme `0x1021`, init `0xFFFF`, MSB en premier, pas de réflexion, pas de XOR final), calculé sur `TYPE + PAYLOAD` uniquement. Implémenté et vérifié par un vecteur de test connu côté firmware ([firmware/protocol/](../firmware/protocol/)) et côté éditeur ([pc-editor/src/protocol/framing.ts](../pc-editor/src/protocol/framing.ts)).
- La resynchronisation après erreur se fait par recherche du prochain `STX` valide (CRC correct).

## 4.4 Catalogue de commandes

| Commande | Sens | Payload (résumé) | Réponse |
|---|---|---|---|
| `CONNECT` | PC→MCU | — | ACK + identifiant de session |
| `GET_INFO` | PC→MCU | — | Version firmware, version protocole, capacités matérielles (nb E/S déclarées, voir [03](03-architecture-materielle.md)) |
| `GET_STATUS` | PC→MCU | — | `state` (IDLE / RUNNING / PAUSED / ERROR), `program_loaded`, `waiting_input`, et selon le cas : `fault` (cause d'une erreur, `"branches"` : plus de 16 branches, `"loop"` : boucle sans délai suffisant, 2026-12-30), `shoot_mode` et `shoot_max_min` (mode tir du programme chargé, 2026-12-03), `chip_temp_c` (température de la puce, 2026-12-03, absente sans sonde, ce n'est pas la température du boîtier) et `lost` (2026-12-04, voir ci-dessous) |
| `GET_INPUTS` | PC→MCU | — | État instantané de chaque canal marqué "entrée" par le programme chargé, par nom (snapshot, best-effort, non temps-réel garanti) |
| `SET_OUTPUT` | PC→MCU | canal, état | ACK — **mode manuel uniquement**, refusé si une séquence est `RUNNING` **ou** `PAUSED` |
| `UPLOAD_PROGRAM` | PC→MCU | JSON programme (potentiellement multi-trames si > MTU) | ACK + résultat de validation/compilation, ou NACK + erreur (nœud/connexion invalide) |
| `DOWNLOAD_PROGRAM` | PC→MCU | — | JSON exact du programme téléversé (conservé tel quel, pas reconstruit depuis l'IR compilée) |
| `START` | PC→MCU | — | ACK, puis le moteur démarre indépendamment du lien |
| `STOP` | PC→MCU | — | ACK, arrêt immédiat, toutes sorties dans un état de repos sûr défini par le programme |
| `PAUSE` | PC→MCU | — | ACK — suspend l'exécution en mémorisant le temps restant de chaque délai en cours, pour une reprise exacte (tranché le 2026-09-16, voir ci-dessous) |
| `RESUME` | PC→MCU | — | **Ajoutée le 2026-09-16, absente du tableau initial** : reprend une séquence en `PAUSE`, chaque délai en cours repart avec exactement le temps qu'il lui restait |
| `RESET` | PC→MCU | — | Réinitialise l'état d'exécution, ne touche pas au programme stocké |
| `GET_LOG` | PC→MCU | — | Vide le ring buffer d'événements horodatés et le renvoie **en JSON** (pas en trame binaire comme envisagé en §4.3 — simplification du 2026-09-17, voir ci-dessous), voir [12](#) mode debug. Ajoute `"dropped":N` quand des événements ont été écrasés avant ce vidage (le journal a un trou), et des événements `plug_fail` pour les commandes de prise non acquittées (2026-11-13) |
| `PEEK_LOG` | PC→MCU | — | Lecture seule des 20 derniers événements, **sans vider** le journal (mémoire séparée de 32 entrées). Ajoutée le 2026-11-14 pour la page web |
| `GET_TRIMS` | PC→MCU | — | Lecture seule du décalage (µs) de chaque délai et impulsion de vanne ou de flash. Ajoutée le 2026-11-14 |
| `SET_TRIM` | PC→MCU | nœud, décalage (µs) | ACK — ajuste la durée d'un délai ou d'une impulsion pendant une séquence, sans renvoyer le programme. Perdu au prochain envoi |
| `GET_PLAN` | PC→MCU | — | Plan d'exécution du programme chargé (ajoutée le 2026-12-04, firmware 0.3.12). Un élément par nœud : `node`, `class` (`static`, `event`, `dynamic` ou `none`) et, pour `static` et `event`, `ref` (nœud de référence), `offset_us` et `armable`. Informatif : le moteur ne le lit pas encore. L'éditeur l'affiche au lieu de le recalculer, pour que les deux ne divergent jamais. Erreur `no program loaded` sans programme |
| `GET_SENSORS` | PC→MCU | — | Lecture des entrées capteur de la carte, quand elle en a (réponse fournie par le HAL). Sinon `{"ok":false,"error":"no sensor inputs on this board"}` |
| `GET_OUTPUTS` | PC→MCU | — | Lecture seule du niveau réel des sorties numériques du programme. Ne modifie aucune sortie. Ajoutée le 2026-11-15 (firmware 0.3.1) |
| `SET_PLUG` | PC→MCU | adresse de prise, action `on` ou `off` | ACK — commande manuelle d'une prise **du programme**, hors séquence uniquement. Refusée sinon. Ajoutée le 2026-11-15 (firmware 0.3.1) |
| `SET_VALVE_LIMIT` | PC→MCU | `max` : entier de 0 à 6 | ACK — nombre de vannes ouvertes en même temps, au plus ; 0 = sans limite (défaut). Gardé en mémoire non volatile de la carte, pas dans le programme. Refusée pendant une séquence. Autorisée depuis la page web. Ajoutée le 2026-12-30 (firmware 0.3.15) |
| `GET_WIFI` / `SET_WIFI` | PC→MCU | identifiants du réseau de la carte | Lecture sans mot de passe / écriture en mémoire non volatile. Ajoutées le 2026-11-13 |
| `PING_PLUG` / `PLUG_CONFIG` | PC→MCU | adresse de prise (et réglages) | Lecture de réponse / réglage des voyants et de l'état au démarrage. Ajoutées le 2026-11-13. Refusées pendant une séquence (`RUNNING` ou `PAUSED`) depuis le firmware 0.3.16 : la carte peut attendre la prise 2 s par requête |

**Réponse en retard (2026-12-30, éditeur).** Les réponses n'ont pas de numéro mais arrivent dans l'ordre des commandes. Après un délai dépassé, l'éditeur envoie `GET_INFO` avant la commande suivante et jette tout ce qui arrive avant sa réponse, seule à contenir `protocol_version`. Aucune autre réponse ne doit donc utiliser ce champ.

**Champ `lost` de `GET_STATUS` (2026-12-04, firmware 0.3.12).** `"lost":{"paused":N,"no_waiter":N,"stale":N,"queue":N}` compte les fronts d'entrée qui n'ont rien déclenché : reçus pendant une PAUSE, sans contexte en attente, périmés, ou perdus par débordement de la file ISR. Les trois premiers sont comptés par exécution, `queue` depuis le démarrage de la carte. Un front n'est jamais perdu sans trace.

**Limite de vannes (2026-12-30, firmware 0.3.15).** `GET_STATUS` renvoie toujours `"valve_limit":N` (0 = sans limite) et `"valves_refused":N`, ouvertures refusées depuis le dernier START. Chaque refus ajoute au journal `{"kind":"valve_refused","channel":"Vanne 5","value":4}` (`value` = la limite). `SET_OUTPUT` sur une vanne en trop répond `too many valves open`.

Chaque commande de contrôle reçoit un ACK/NACK explicite avec code d'erreur — jamais de timeout silencieux côté GUI.

### Décisions du 2026-09-16 (tranchées, plus ouvertes)

- **État sûr au STOP** : configurable par bloc de sortie à état persistant (VANNE/LASER/SOLÉNOÏDE/SORTIE NUMÉRIQUE — pas les impulsions, qui reviennent seules au repos), via un paramètre `safeState` (défaut `off`, dé-énergisé — convention de sécurité électrique de [03](03-architecture-materielle.md) §3.4). Implémenté dans `firmware/protocol/src/tf_program_compiler.c` (table canal→état sûr construite à la compilation) et `firmware/engine/src/scheduler.c` (`scheduler_stop_all` l'applique). Si deux blocs déclarent un état sûr différent pour le même canal, le dernier traité dans l'ordre du tableau `nodes` du programme l'emporte — limite documentée, pas un cas géré finement.
- **PAUSE/RESUME** : "suspendre et reprendre pile où ça s'était arrêté" pour un délai en cours (le temps restant est préservé exactement, voir `scheduler_pause`/`scheduler_resume`). Un événement d'entrée (photogate, etc.) survenant pendant une pause est **manqué, pas mis en file** — plus simple à implémenter, documenté comme limite distincte du cas des délais.

### Décisions du 2026-09-17

- **GET_INPUTS/SET_OUTPUT/DOWNLOAD_PROGRAM/GET_LOG implémentés**, testés comme le reste sans matériel (`firmware/tests/test_io_and_log.c`). **Limite acceptée** : GET_INPUTS/SET_OUTPUT ne connaissent que les canaux déjà interned par le programme actuellement chargé — il n'existe pas de registre de canaux indépendant d'un programme, donc pas de test d'E/S possible avant tout envoi de programme. Un vrai registre de canaux HAL aura plus de sens une fois le mappage GPIO réel en place (Phase 6) ; ce n'est pas traité comme un oubli mais comme un report délibéré.
- **GET_LOG renvoie du JSON, pas la trame binaire d'événement envisagée en §4.3.** Simplification délibérée pour cette étape (pas de format binaire de log à maintenir en plus du JSON) ; à revoir si le volume d'événements devient un problème de bande passante réel, mesuré en pratique plutôt que supposé.
- **Pas de simulation logicielle du contrôleur pour combler l'absence de matériel.** Question posée explicitement : soit attendre un vrai ESP32-S3 (Phase 6), soit dupliquer le moteur en TypeScript pour l'éditeur, soit compiler le firmware C en WebAssembly. Réponse retenue : **attendre le vrai matériel** — pas de duplication de logique à maintenir.
- **Câblage du transport Web Serial réel côté éditeur, même en l'absence de matériel** (`pc-editor/src/protocol/serialTransport.ts`, même jour) : ceci ne contredit pas la décision précédente — il ne s'agit pas d'une simulation du contrôleur, seulement du code de connexion/trame côté PC (déjà écrit et testé en §4.3/§4.4) relié aux boutons Connecter/Envoyer/Démarrer/Arrêter de l'éditeur. Sans carte branchée il n'y a personne pour répondre, donc **jamais testé de bout en bout contre un vrai firmware** ; à vérifier dès que la carte de référence ESP32-S3 sera disponible.

## 4.5 Versionnement et négociation

`GET_INFO` renvoie `protocol_version` (entier). Le GUI **doit** vérifier la compatibilité avant tout `UPLOAD_PROGRAM` et refuser/avertir en cas d'incompatibilité majeure, plutôt que d'envoyer un programme dans un format que le firmware ne comprend pas. Voir stratégie de compatibilité du format de programme lui-même en [05](05-format-programme.md) §5.5.

## 4.8 Mise à jour du firmware par USB (2026-11-06)

Une image firmware est envoyée en morceaux sur le même port USB CDC que le programme. Elle est écrite dans l'autre partition applicative (`ota_0` / `ota_1`, voir `firmware/hal/esp32s3/example_app/partitions.csv`) ; la carte ne redémarre dessus qu'à la fin, et revient à l'ancienne image si la nouvelle ne se confirme pas au démarrage.

| Commande | Champs | Réponse |
|---|---|---|
| `UPDATE_BEGIN` | `size` (octets), `crc32` (CRC-32 IEEE de l'image entière) | `{"ok":true}` ou erreur |
| `UPDATE_CHUNK` | `offset` (doit valoir exactement le total déjà reçu), `data` (base64 standard, ≤ 1368 caractères, soit ≤ 1024 octets bruts) | `{"ok":true}` ou erreur |
| `UPDATE_END` | — | `{"ok":true,"restart":true}` ; la carte redémarre environ 1,5 s après |

- `UPDATE_BEGIN` est refusé pendant une séquence (`sequence active`) ; à l'accepter, toutes les sorties passent en état sûr (STOP) avant l'écriture.
- Une erreur (morceau hors d'ordre, CRC faux, image incomplète) laisse l'ancienne image en place. Un nouvel `UPDATE_BEGIN` repart de zéro.
- Une carte sans stockage de mise à jour répond `update not supported`.
- Après redémarrage, la nouvelle image doit appeler la confirmation de démarrage (`esp_ota_mark_app_valid_cancel_rollback`, fait dans `fw_update_init`). Sans elle, le bootloader revient à l'ancienne image au redémarrage suivant.

Le CRC-32 est le CRC-32 IEEE (zlib, polynôme 0xEDB88320) : `binascii.crc32` en Python donne la même valeur. Logique portable : `protocol/src/tf_update.c` (tests : `firmware/tests/test_update.c`). Liaison au matériel : `hal/esp32s3/fw_update.c`.

La première installation de ce mécanisme se fait par le port UART (la table de partitions change). Les mises à jour suivantes passent par le port USB.
