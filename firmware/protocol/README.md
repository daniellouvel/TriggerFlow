# TriggerFlow — protocole PC ↔ ESP32-S3 (Phase 4)

Implémentation du protocole décrit dans [docs/04-protocole-communication.md](../../docs/04-protocole-communication.md), testée intégralement sur hôte (aucun matériel ESP32-S3 nécessaire — voir [firmware/README.md](../README.md) pour pourquoi).

## Structure

```
firmware/protocol/
  include/  tf_json.h, tf_framing.h, tf_program_compiler.h, tf_commands.h
  src/      implémentations correspondantes
```

## Les quatre couches, dans l'ordre où une commande les traverse

1. **`tf_framing`** — trame binaire `[STX][LEN][TYPE][PAYLOAD][CRC16][ETX]` ([docs/04](../../docs/04-protocole-communication.md) §4.3). Le CRC16 utilisé est **CRC-16/CCITT-FALSE** (poly `0x1021`, init `0xFFFF`, MSB-first, pas de réflexion, pas de XOR final) — la doc initiale disait juste "CRC16" sans préciser la variante ; c'est maintenant tranché ici et vérifié par un vecteur de test connu (`CRC16("123456789") == 0x29B1`).
2. **`tf_json`** — tokenizer JSON minimal, sans allocation dynamique (objets/tableaux/chaînes/nombres/booléens, échappements de base). Volontairement pas une bibliothèque JSON générale : juste ce dont le format de programme et les commandes ont besoin.
3. **`tf_program_compiler`** — JSON du programme ([docs/05-format-programme.md](../../docs/05-format-programme.md)) → `Graph`/`NodeIR` exécutables par le moteur ([docs/05](../../docs/05-format-programme.md) §5.4). Rejette explicitement (jamais de comportement silencieusement incorrect) : version non supportée, type de bloc non compilé par ce firmware, jonction illégale (plusieurs connexions entrantes vers un bloc non `joinCapable`), référence de nœud inconnue, etc.
4. **`tf_commands`** — dispatch des commandes JSON (`{"cmd": "..."}`) sur un `tf_device_t` (état + moteur + programme compilé).

## Commandes implémentées

| Commande | Implémentée | Notes |
|---|---|---|
| `CONNECT`, `GET_INFO` | Oui | Réponses statiques |
| `GET_STATUS` | Oui | État courant + programme chargé ou non |
| `UPLOAD_PROGRAM` | Oui | Compile via `tf_program_compiler`, rejette avec message d'erreur + index de nœud si invalide |
| `START` | Oui | Échoue proprement si aucun programme n'est chargé |
| `STOP`, `RESET` | Oui (partiel) | Libère tous les contextes d'exécution ; **ne force pas** les sorties dans un état de repos sûr — cette partie de la spec ([docs/04](../../docs/04-protocole-communication.md) §4.4) demande un état de repos par sortie qui n'est pas encore défini |
| `GET_INPUTS`, `SET_OUTPUT` | Non | Nécessitent une vraie HAL avec de vrais canaux câblés (Phase 6) |
| `PAUSE` | Non | Sémantique explicitement laissée ouverte dans [docs/06](../../docs/06-moteur-de-blocs.md) §6.5 |
| `DOWNLOAD_PROGRAM` | Non | Nécessite de conserver le JSON d'origine, pas seulement l'IR compilée |
| `GET_LOG` | Non | Nécessite le ring buffer d'événements de [docs/02](../../docs/02-architecture-logicielle.md) §2.3 |

Une commande non implémentée reçoit `{"ok":false,"error":"unknown or unsupported command"}` — jamais une réponse qui prétend avoir fonctionné.

## Miroir côté PC

[pc-editor/src/protocol/framing.ts](../../pc-editor/src/protocol/framing.ts) et [commands.ts](../../pc-editor/src/protocol/commands.ts) réimplémentent le même format binaire (même CRC16, vérifié par le même vecteur de test connu). Aucun transport réel n'est branché dessus encore (Web Serial suppose un vrai ESP32-S3 en face, qui n'existe pas avant la Phase 6) — mais l'encodage/décodage est prêt à être branché sur un transport dès qu'il y en aura un.

## Tests

`firmware/tests/run.sh` compile et exécute tout (105 vérifications au total pour l'ensemble du firmware, dont ~50 pour le protocole seul) :
- `test_json.c` — tokenizer JSON
- `test_framing.c` — trame binaire, y compris le vecteur CRC16 connu et les cas de resynchronisation
- `test_program_compiler.c` — compile les deux exemples gouttes d'eau exacts de la spec et rejoue les mêmes assertions que `test_linear_sequence.c`/`test_parallel_branches.c`, plus les cas de rejet (version invalide, type inconnu, jonction illégale, référence inconnue)
- `test_commands.c` — séquence complète de commandes (upload → start → stop) plus un aller-retour complet à travers la trame binaire
