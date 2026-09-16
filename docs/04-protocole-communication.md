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
| `GET_STATUS` | PC→MCU | — | État moteur (IDLE / RUNNING / PAUSED / ERROR), programme chargé (id + version), horodatage interne |
| `GET_INPUTS` | PC→MCU | — | État instantané de toutes les entrées (snapshot, best-effort, non temps-réel garanti) |
| `SET_OUTPUT` | PC→MCU | canal, état | ACK — **mode manuel uniquement**, refusé si une séquence est `RUNNING` |
| `UPLOAD_PROGRAM` | PC→MCU | JSON programme (potentiellement multi-trames si > MTU) | ACK + résultat de validation/compilation, ou NACK + erreur (nœud/connexion invalide) |
| `DOWNLOAD_PROGRAM` | PC→MCU | — | JSON du programme actuellement stocké |
| `START` | PC→MCU | — | ACK, puis le moteur démarre indépendamment du lien |
| `STOP` | PC→MCU | — | ACK, arrêt immédiat, toutes sorties dans un état de repos sûr défini par le programme |
| `PAUSE` | PC→MCU | — | ACK — sémantique documentée par type de bloc (voir [06](06-moteur-de-blocs.md) §6.5) car "pauser" un timer matériel armé n'est pas anodin |
| `RESET` | PC→MCU | — | Réinitialise l'état d'exécution, ne touche pas au programme stocké |
| `GET_LOG` | PC→MCU | filtre optionnel | Flux d'événements horodatés (trame binaire, §4.3), voir [12](#) mode debug |

Chaque commande de contrôle reçoit un ACK/NACK explicite avec code d'erreur — jamais de timeout silencieux côté GUI.

## 4.5 Versionnement et négociation

`GET_INFO` renvoie `protocol_version` (entier). Le GUI **doit** vérifier la compatibilité avant tout `UPLOAD_PROGRAM` et refuser/avertir en cas d'incompatibilité majeure, plutôt que d'envoyer un programme dans un format que le firmware ne comprend pas. Voir stratégie de compatibilité du format de programme lui-même en [05](05-format-programme.md) §5.5.
