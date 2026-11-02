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
| `STOP`, `RESET` | Oui | Libère tous les contextes d'exécution **et** force chaque canal de sortie à état persistant vers son état sûr configuré (décidé le 2026-09-16, [docs/04](../../docs/04-protocole-communication.md) §4.4 mise à jour) |
| `PAUSE`, `RESUME` | Oui | Suspend/reprend en préservant exactement le temps restant de chaque délai en cours (`scheduler_pause`/`scheduler_resume`) ; un événement d'entrée survenant pendant la pause est manqué, pas mis en file — limite documentée. `RESUME` n'était pas dans le tableau initial de [docs/04](../../docs/04-protocole-communication.md) §4.4, ajoutée le 2026-09-16 pour que PAUSE ait un chemin de retour |
| `GET_INPUTS` | Oui | Renvoie l'état courant de chaque canal marqué "entrée" par le programme chargé, par nom (`{"inputs":{"PHOTOGATE 1":true,"AIN 1":250}}`) -- **limite** : uniquement les canaux déjà connus du programme actuellement chargé, pas de registre de canaux indépendant d'un programme (voir note ci-dessous) |
| `SET_OUTPUT` | Oui | Mode manuel : refusé tant qu'une séquence est active (`RUNNING` ou `PAUSED`), sinon écrit directement le canal nommé |
| `DOWNLOAD_PROGRAM` | Oui | Renvoie le JSON exact qui a été téléversé (conservé tel quel, pas reconstruit depuis l'IR compilée) |
| `GET_LOG` | Oui | Vide le ring buffer d'événements ([docs/02](../../docs/02-architecture-logicielle.md) §2.3, `firmware/engine/src/tf_event_log.c`) — écritures de sortie, impulsions, arrivées d'entrée, horodatées, et depuis le 2026-11-02 `measure` (temps d'un Chronomètre, 0 si l'arrivée n'est pas vue) et `delay_calc` (délai attendu par un Délai calculé), avec `node_index` et `value` en µs ; une lecture consomme (pas de relecture de la même fenêtre) |
| `GET_SENSORS` | Carte V3 seulement | État des six entrées capteur : tension d'identification, capteur reconnu, gain, seuil, pull-up, réglage manuel ou automatique (`{"ok":true,"powered":true,"supply_mv":5000,"sensors":[{"input":1,"id_mv":430,"sensor":"audio",...}]}`). Fourni par la carte via `tf_device_t.sensors_json` (valeurs en cache, relues chaque seconde) ; ailleurs, réponse `ok:false` |
| `PROBE_INPUT` | Carte V3, hors séquence | `{"cmd":"PROBE_INPUT","input":1,"gain":4,"pullup":false}` → `{"ok":true,"input":1,"min_mv":820,"max_mv":2140}`. Niveau mini et maxi du signal après le gain, trouvés en balayant le seuil du comparateur (8 paliers de recherche dichotomique par borne, fenêtre de 20 ms par palier, `window_ms` de 5 à 200 en option) ; dure environ 0,4 s. Le seuil, le gain et le tirage de l'entrée reviennent ensuite à leurs réglages normaux (`tf_input_test.h`) |
| `WATCH_INPUT` | Carte V3, hors séquence | `{"cmd":"WATCH_INPUT","input":1,"gain":4,"pullup":false,"threshold_mv":1900,"edge":"rising"}` → `{"ok":true}`. Arme le compteur de fronts (PCNT) de l'entrée à ce seuil, pour tester un évènement bref. Reste actif jusqu'à `WATCH_STOP`, un nouveau `PROBE_INPUT`/`WATCH_INPUT` ou un `START` |
| `WATCH_STATUS` | Carte V3 | `{"ok":true,"input":1,"edges":3}` ; `"input":0` quand aucun test n'est armé |
| `WATCH_STOP` | Carte V3 | Arrête le test, l'entrée retrouve ses réglages normaux |
| `FLASH_TEST` | Carte V3, hors séquence | `{"cmd":"FLASH_TEST","output":"Flash 1","input":3,"threshold_mv":1650,"edge":"rising","pulse_us":1000,"timeout_ms":100}` → `{"ok":true,"latency_us":423}`. Un éclair d'un étalonnage : impulsion sur la sortie (par le dernier index de canal, que le programme chargé doit laisser libre), puis attente active du front du capteur de lumière sur l'entrée, avec la même horloge à 1 µs. Erreurs : sortie inconnue, capteur déjà au-dessus du seuil avant l'éclair, aucun éclair vu |
| `SET_TRIM` | Oui, même pendant une séquence | `{"cmd":"SET_TRIM","node":4,"trim_us":-25}` → `{"ok":true,"node":4,"trim_us":-25}`. Correction en direct d'un `DELAY` ou `DELAY_CALC` (`node` = position dans le tableau `nodes` envoyé, comme `node_index` de `GET_LOG`), bornée à ±1 s, prise en compte au passage suivant dans le bloc. Effacée par le prochain `UPLOAD_PROGRAM` |

**Limite connue (GET_INPUTS/SET_OUTPUT)** : les canaux n'existent que comme sous-produit de la compilation d'un programme précis (`intern_channel`) — il n'y a pas de registre de canaux indépendant d'un programme. Tester une E/S avant tout envoi de programme n'est donc pas encore possible ; ça demanderait un vrai registre de canaux HAL, qui a plus de sens une fois le mappage GPIO réel (Phase 6) en place.

Une commande non implémentée reçoit `{"ok":false,"error":"unknown or unsupported command"}` — jamais une réponse qui prétend avoir fonctionné.

## Miroir côté PC

[pc-editor/src/protocol/framing.ts](../../pc-editor/src/protocol/framing.ts) et [commands.ts](../../pc-editor/src/protocol/commands.ts) réimplémentent le même format binaire (même CRC16, vérifié par le même vecteur de test connu). Un vrai transport Web Serial est câblé dessus depuis le 2026-09-17 ([serialTransport.ts](../../pc-editor/src/protocol/serialTransport.ts)) mais jamais testé contre un vrai ESP32-S3, faute de carte disponible — rien ne répond en face pour l'instant.

## Tests

`firmware/tests/run.sh` compile et exécute tout (166 vérifications au total pour l'ensemble du firmware) :
- `test_json.c` — tokenizer JSON
- `test_framing.c` — trame binaire, y compris le vecteur CRC16 connu et les cas de resynchronisation
- `test_program_compiler.c` — compile les deux exemples gouttes d'eau exacts de la spec et rejoue les mêmes assertions que `test_linear_sequence.c`/`test_parallel_branches.c`, plus les cas de rejet (version invalide, type inconnu, jonction illégale, référence inconnue)
- `test_commands.c` — séquence complète de commandes (upload → start → stop) plus un aller-retour complet à travers la trame binaire
- `test_conditionals.c` — IF/COMPARE/AND/OR/NOT et LOOP/COUNTER
- `test_safe_state.c` — STOP force chaque canal vers son état sûr configuré, laisse les canaux sans état sûr déclaré intacts
- `test_pause_resume.c` — un délai en cours pausé puis repris retombe exactement sur le temps qu'il lui restait, pas sur une durée décalée par le temps écoulé pendant la pause
- `test_io_and_log.c` — GET_INPUTS par nom, SET_OUTPUT (autorisé/refusé selon l'état), DOWNLOAD_PROGRAM (octet pour octet), GET_LOG (séquence d'événements, vidage réel du buffer)
