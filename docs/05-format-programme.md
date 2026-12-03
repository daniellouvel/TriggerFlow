# 5. Format du programme

## 5.1 Deux représentations distinctes

| Représentation | Rôle | Où elle vit |
|---|---|---|
| **Graphe JSON** (source de vérité éditable) | Édition, sauvegarde, versionnement, échange PC↔MCU | PC (fichier `.tfprog`), transféré tel quel via `UPLOAD_PROGRAM`/`DOWNLOAD_PROGRAM` |
| **IR compilée** (représentation d'exécution) | Exécution déterministe, sans allocation dynamique | ESP32 uniquement, générée à partir du JSON à l'upload, stockée en flash/NVS |

Le GUI ne manipule et ne sauvegarde **que** le JSON. L'IR est un détail d'implémentation du moteur ESP32, non exposé au format de fichier (voir [06](06-moteur-de-blocs.md) §6.2).

## 5.2 Le graphe est un graphe orienté, pas une séquence

Contrairement à l'exemple simplifié de la demande initiale, le format doit supporter :

- des **branches parallèles** (un nœud avec plusieurs connexions sortantes, ex. `START` → `VALVE1` et `START` → `VALVE2` simultanément) ;
- des nœuds à **plusieurs ports de sortie nommés** (ex. `IF` → port `true` / port `false`, `LOOP` → port `done` / port `continue`) ;
- des **jonctions** explicites (ex. `WAIT` qui attend que N branches convergent — sémantique détaillée en [08](08-synchronisation.md) §8.3).

Les connexions référencent donc `(node_id, port)` et non seulement `node_id`.

**Opérandes de valeur (ajoutés le 2026-09-17, unifiés sur le flux de contrôle le 2026-09-18)** : un bloc `VARIABLE`, ou un bloc logique câblé (`IF`/`COMPARE`/`LOGIC`/`NOT`), expose *la dernière valeur qu'il a calculée* (une capture à l'instant de son exécution, pas un signal continu -- le moteur n'exécute jamais deux blocs "en même temps" au sens d'un vrai circuit) à quiconque le câble sur son entrée `"in"` normale. Il n'existe **pas** de port ou de connexion séparée pour ça (décision du 2026-09-17 abandonnée le lendemain, après un usage réel qui a montré que les deux fils — séquence et valeur — étaient toujours créés ensemble entre les deux mêmes blocs, jamais l'un sans l'autre) : tout bloc câblé sur l'entrée d'un consommateur de valeur (`IF`/`COMPARE`/`LOGIC`/`NOT`) devient automatiquement un de ses opérandes, dans l'ordre où les connexions arrivent — arité fixe (une seule entrée) pour `IF`/`NOT`/`COMPARE`, dynamique (jusqu'à 4) pour `LOGIC`. Ces opérandes sont dérivés des mêmes connexions `(node_id, port)` qui pilotent déjà l'atteignabilité et les jonctions (`in_edge_count`) -- ils vivent dans `NodeIR.value_sources[]` côté moteur compilé (voir [06](06-moteur-de-blocs.md) §6.4 et `docs/11-reference-blocs.md` §11.1/§11.2), mais n'ont plus de représentation JSON distincte. Toute source câblée sur l'entrée d'un tel bloc doit produire une valeur (`produces_value`), et l'arité doit être exactement respectée -- une erreur de compilation stricte, contrairement à un port de branchement (`true`/`false`) laissé non câblé, qui reste une impasse légitime.

## 5.3 Schéma JSON

```json
{
  "version": 1,
  "name": "Water Drop Test",
  "metadata": {
    "created": "2026-09-16T00:00:00Z",
    "author": "daniel.louvel@gmail.com"
  },
  "nodes": [
    { "id": 1, "type": "START" },
    { "id": 2, "type": "OUTPUT", "params": { "channel": 1, "state": true } },
    { "id": 3, "type": "DELAY", "params": { "duration": 20, "unit": "ms" } },
    { "id": 4, "type": "OUTPUT", "params": { "channel": 1, "state": false } },
    { "id": 5, "type": "WAIT_INPUT", "params": { "channel": "photogate_1", "edge": "rising" } },
    { "id": 6, "type": "DELAY", "params": { "duration": 8250, "unit": "us" } },
    { "id": 7, "type": "FLASH_TRIGGER", "params": { "channel": "flash_1", "pulse_width": 100, "pulse_unit": "us" } }
  ],
  "connections": [
    { "from": { "node": 1, "port": "out" }, "to": { "node": 2, "port": "in" } },
    { "from": { "node": 2, "port": "out" }, "to": { "node": 3, "port": "in" } },
    { "from": { "node": 3, "port": "out" }, "to": { "node": 4, "port": "in" } },
    { "from": { "node": 4, "port": "out" }, "to": { "node": 5, "port": "in" } },
    { "from": { "node": 5, "port": "out" }, "to": { "node": 6, "port": "in" } },
    { "from": { "node": 6, "port": "out" }, "to": { "node": 7, "port": "in" } }
  ]
}
```

Chaque type de nœud déclare son propre schéma de `params` (voir catalogue de blocs, [06](06-moteur-de-blocs.md) §6.4).

**Repérage d'un bloc (`ui`, ajouté le 2026-11-05).** Champ optionnel au niveau du nœud, à côté de `position` : `"ui": { "label": "Vanne goutte", "color": "red" }`. `label` est le nom affiché sur le canevas (40 caractères max dans l'éditeur), `color` une clé de `pc-editor/src/model/blockColors.ts` (`red`, `orange`, `yellow`, `green`, `teal`, `blue`, `purple`, `pink`). Les deux sont **présentation seulement** : le firmware ne les lit pas et les ignore, comme `position`. Absent = bloc sans nom ni couleur, et un fichier sans `ui` reste valide tel quel. Le champ `unit` pour toute durée est **obligatoire** et vaut `us`, `ms` ou `s` (exigence §3 de la demande) ; en interne, tout est normalisé en microsecondes dès la compilation (voir §5.4).

**Mode tir (`shoot_mode`, paramètre du bloc `START`, ajouté le 2026-12-03).** `"params": { "shoot_mode": "on" }` demande à la carte de couper son Wi-Fi pendant l'exécution du programme et de le rallumer à la fin ou au `STOP`. Valeurs : `"on"` ou `"off"` ; absent = `"off"`, et un fichier sans ce paramètre reste valide tel quel. Une autre valeur est refusée (`TF_COMPILE_BAD_SHOOT_MODE`). `"shoot_max_min"` (nombre entier de minutes, 0 à 1440, 5 si absent, 0 = sans limite) borne la coupure : passé ce délai, le Wi-Fi revient même si le programme tourne encore, pour que le téléphone puisse l'arrêter. Une valeur hors de cette plage est refusée avec le même code. Un bloc `SMART_PLUG` reste permis : la carte ne coupe le Wi-Fi qu'après l'envoi des commandes de prise du début, et garde celles données pendant le tir pour le retour du Wi-Fi. Le paramètre est sur `START` plutôt qu'au niveau du fichier pour suivre le graphe partout (enregistrement, brouillon, envoi). Comportement de la carte : voir `firmware/CLAUDE.md`, « Mode tir ».

## 5.4 Compilation JSON → IR (côté ESP32)

À l'upload, le firmware :

1. **Valide** le graphe : types de nœuds connus, ports connus, pas de connexion vers un port d'entrée déjà occupé (sauf jonctions explicites), pas de canal matériel référencé hors de la plage déclarée par la HAL.
2. **Résout** les références (`node_id` → index dans un tableau statique).
3. **Normalise** toutes les durées en un tick interne unique (voir [07](07-timing-esp32s3.md) pour le choix de la base de temps).
4. **Émet** une IR sous forme de tableaux de taille fixe :
   - table des nœuds (type + offset des paramètres) ;
   - table des arêtes (adjacence par index) ;
   - pool de contextes d'exécution (voir [06](06-moteur-de-blocs.md) §6.2) dimensionné au nombre maximal de branches actives simultanées présentes dans le graphe.
5. **Rejette** l'upload avec une erreur explicite si une limite structurelle est dépassée (nombre de nœuds, de branches parallèles, profondeur) plutôt que de tronquer silencieusement.

Cette IR est ce qui est réellement stocké en NVS pour le démarrage autonome ; le JSON d'origine est conservé en flash à part uniquement pour permettre `DOWNLOAD_PROGRAM` (ré-édition fidèle par le GUI).

## 5.5 Compatibilité ascendante

- `version` est un entier incrémental du **format**, distinct de la version du firmware et du protocole (voir [04](04-protocole-communication.md) §4.5).
- Un firmware doit pouvoir lire tout `version` ≤ sa version supportée maximale, via des règles de migration explicites (ex. "si `version < 2` et champ `unit` absent, défaut `ms`").
- Un nouveau type de bloc ou un nouveau paramètre optionnel **n'incrémente pas** la version majeure si les programmes existants restent valides sans modification (ajout rétrocompatible).
- Toute modification qui changerait le sens d'un champ existant est interdite ; il faut créer un nouveau champ.
