# 11. Référence des blocs

Cette référence décrit ce que fait **réellement** chaque bloc du catalogue (`pc-editor/src/model/blocks.ts`, `firmware/engine/src/block_registry.c`), pas ce que son nom pourrait suggérer. Beaucoup de blocs qui semblent différents dans la palette partagent en réalité exactement le même exécuteur firmware — c'est délibéré (§3.3 de [03-architecture-materielle.md](03-architecture-materielle.md) : les blocs spécialisés sont des abstractions logicielles sur des E/S génériques, jamais des chemins matériels séparés), mais ça veut dire qu'il ne faut pas s'attendre à une nuance de comportement entre, par exemple, VALVE et SOLENOID : il n'y en a aucune.

Écrit le 2026-09-17 en vérifiant chaque bloc contre `REGISTRY[]` dans `block_registry.c` -- pas depuis la mémoire de ce que chaque bloc "devrait" faire. Deux écarts réels entre l'interface et le firmware ont été trouvés et corrigés au passage (voir [pc-editor/README.md](../pc-editor/README.md) : bloc ANALOG_INPUT retiré, champs `count`/`threshold`/`duty`/`freq` qui s'exportaient en chaîne). D'autres écarts, moins graves, restent présents et sont documentés ci-dessous plutôt que cachés (§11.7).

## 11.1 Conventions communes

- **Canal (`channel`)** : texte libre, pas une liste déroulante. Deux blocs qui utilisent exactement la même chaîne (comparaison sensible à la casse, `strcmp`) désignent le même canal physique -- `"OUT 1"` et `"Out 1"` seraient deux canaux différents. Longueur maximale : 23 caractères (le firmware tronque silencieusement au-delà, `channel_names[][24]`). Le nom lui-même n'a aucune signification pour le firmware : `"OUT 1"`, `"Vanne gauche"` ou `"canal_3"` sont interchangeables, seule la chaîne compte.
- **Port "in"/"out"** : chaque bloc a un port d'entrée `"in"` (sauf START, qui n'en a pas) et un ou plusieurs ports de sortie. Un bloc à ports nommés (`true`/`false`, `continue`/`done`) suit toujours cet ordre pour la première connexion continuée automatiquement lors d'une insertion sur une liaison (voir [pc-editor/README.md](../pc-editor/README.md)).
- **Point de jonction (`joinCapable`)** : la plupart des blocs refusent une deuxième connexion entrante (le port `"in"` ne peut avoir qu'un seul câble). Seuls WAIT, PHOTOGATE, LOOP et COUNTER acceptent plusieurs entrées -- pour LOOP/COUNTER c'est ce qui permet à l'arc de retour de la boucle de reconverger sur le même nœud (voir §11.2).
- **État sûr au STOP (`safeState`)** : uniquement sur les sorties qui maintiennent un niveau (DIGITAL_OUTPUT/VALVE/LASER/SOLENOID/PWM) -- jamais sur une impulsion, qui revient seule au repos une fois le périphérique matériel terminé.

Limites réelles actuelles (`firmware/engine/include/scheduler.h`, `firmware/protocol/include/tf_program_compiler.h`) :

| Limite | Valeur | Constante |
|---|---|---|
| Nœuds par programme | 64 | `TF_COMPILE_MAX_NODES` |
| Canaux distincts par programme | 32 | `TF_MAX_CHANNELS` / `TF_COMPILE_MAX_CHANNELS` |
| Longueur d'un nom de canal | 23 caractères | `channel_names[][24]` |
| Branches parallèles actives simultanément | 16 | `TF_MAX_CONTEXTS` |
| Arêtes sortantes par nœud | 4 | `TF_MAX_OUT_EDGES` |

## 11.2 Contrôle

| Bloc | Ports | Ce qu'il fait |
|---|---|---|
| **Départ** (`START`) | 0 entrée, 1 sortie | Point d'entrée unique du graphe. `UPLOAD_PROGRAM` le repère à la compilation ; `START` (la commande protocole) crée le premier contexte d'exécution ici. |
| **Fin** (`END`) | 1 entrée, 0 sortie | Termine **cette branche seulement** -- libère son contexte d'exécution (`EXEC_HALT`). Les autres branches parallèles continuent normalement. |
| **Stop** (`STOP`) | 1 entrée, 0 sortie | **Exactement le même exécuteur que END, aucune différence de comportement.** ⚠️ Ce bloc dans le graphe ne force **pas** l'état sûr des sorties et n'arrête **pas** les autres branches -- c'est la commande protocole `STOP` (bouton "Arrêter" de l'éditeur) qui fait ça (`scheduler_stop_all`), pas ce bloc. Un bloc STOP au milieu d'un graphe se comporte comme un END : il termine juste la branche qui l'atteint. |
| **Si** (`IF`) | 1 entrée, 2 sorties (`true`/`false`) | Lit l'état numérique actuel du canal choisi (`hal_digital_read`, lecture matérielle directe, pas une valeur propagée par fil). Branche vers `true` si HIGH, `false` si LOW. |
| **Comparer** (`COMPARE`) | 1 entrée, 2 sorties (`true`/`false`) | Lit une valeur analogique (`hal_analog_read`) et la compare à un seuil littéral avec l'opérateur choisi (`=`,`≠`,`<`,`>`,`≤`,`≥`). Branche `true` si la comparaison est vraie. |
| **Et** (`AND`) | 1 entrée, 2 sorties (`true`/`false`) | `true` seulement si les deux canaux (`channel` et `channel B`) sont HIGH. |
| **Ou** (`OR`) | 1 entrée, 2 sorties (`true`/`false`) | `true` si au moins un des deux canaux est HIGH. |
| **Non** (`NOT`) | 1 entrée, 2 sorties (`true`/`false`) | `true` si le canal est LOW (inverse de IF). |
| **Boucle** (`LOOP`) | 1 entrée (jonction), 2 sorties (`continue`/`done`) | Répète le sous-graphe branché sur `continue` exactement `count` fois, via un vrai arc de retour dans le graphe (pas de bloc VARIABLE, pas de fil porteur de valeur) -- reconnecter la sortie de la dernière étape de la boucle vers l'entrée du bloc BOUCLE lui-même. Compte les arrivées (première entrée **et** chaque retour de boucle), sort vers `done` une fois `count` atteint. |
| **Compteur** (`COUNTER`) | identique à BOUCLE | **Exactement le même exécuteur que BOUCLE, aucune différence.** Un nom différent pour le même mécanisme -- utile pour clarifier l'intention du graphe (« ceci compte des occurrences » vs « ceci répète une séquence »), mais mécaniquement interchangeable. |

IF/COMPARE/AND/OR/NOT/BOUCLE/COMPTEUR utilisent tous le même mécanisme de branchement exclusif : une seule des sorties nommées est prise, jamais les deux (`EXEC_BRANCH`, décidé le 2026-09-16).

## 11.3 Temporel

| Bloc | Ce qu'il fait |
|---|---|
| **Délai** (`DELAY`) | Attend la durée indiquée puis continue. Lit l'horloge une fois à l'entrée du bloc, s'arme sur une alarme matérielle (GPTimer), aucune boucle logicielle. |
| **Minuteur** (`TIMER`) | **Exactement le même exécuteur que DÉLAI.** |
| **Attente** (`WAIT`) | Un alias temporel supplémentaire de DÉLAI -- malgré son nom, ce bloc n'attend **pas** un signal externe (ça, c'est le rôle des blocs "Entrée", §11.4) ; il attend juste que le temps s'écoule. |
| **Délai d'expiration** (`TIMEOUT`) | **Toujours le même exécuteur que DÉLAI.** ⚠️ Le nom suggère qu'il pourrait faire la course avec un bloc d'entrée en parallèle (annuler l'attente si le délai expire avant qu'un événement arrive) -- ce n'est **pas encore implémenté**. Une vraie course entre TIMEOUT et une branche d'entrée demanderait une primitive d'ordonnanceur ("annuler un contexte frère") qui n'existe pas encore. Pour l'instant, TIMEOUT se comporte comme un simple délai, rien de plus. |

Différence entre "Délai" et "Minuteur" : aucune dans le comportement actuel -- deux noms pour la même chose, à choisir selon ce qui est le plus clair dans le graphe.

Le champ **Mode** (Relatif/Absolu) sur DÉLAI est actuellement **sans effet** : le compilateur ne le lit jamais, le délai est toujours relatif à l'instant où le bloc est atteint. Voir §11.7.

## 11.4 Entrée

| Bloc | Jonction (`joinCapable`) | Ce qu'il fait |
|---|---|---|
| **Attente** (`WAIT`) | oui | Attend un événement sur le canal (front matériel/ISR), puis continue. |
| **Cellule photoélectrique** (`PHOTOGATE`) | oui | **Même exécuteur que Attente.** |
| **Entrée numérique** (`DIGITAL_INPUT`) | non | **Même exécuteur.** |
| **Front d'entrée** (`INPUT_EDGE`) | non | **Même exécuteur.** |
| **Déclencheur externe** (`TRIGGER`) | non | **Même exécuteur.** |
| **Capteur** (`SENSOR`) | non | **Même exécuteur.** |
| **Capteur piézo** (`PIEZO`) | non | **Même exécuteur.** |

Ces sept blocs sont **strictement identiques** en comportement : ils attendent un événement sur leur canal puis continuent. Ce qui les distingue dans la palette, c'est uniquement le nom, le canal par défaut et l'icône -- utile pour rendre un graphe lisible ("un signal de PHOTOGATE 1" plutôt qu'un vague "Attente"), mais ça n'affecte rien côté firmware.

Seuls Attente et Cellule photoélectrique acceptent plusieurs connexions entrantes (`joinCapable`) -- une jonction où **toutes** les branches convergentes doivent arriver avant de continuer (barrière, [08-synchronisation.md](08-synchronisation.md) §8.3). Les cinq autres refusent une deuxième connexion sur leur port d'entrée.

**Corrigé le 2026-09-17** : le champ **Front** (Montant/Descendant) sur Front d'entrée et Cellule photoélectrique a maintenant un effet réel. Le compilateur stocke la direction par canal (`Graph.channel_edge_falling`, `tf_program_compiler.c`) ; côté matériel réel, `hal_esp32s3_register_input_callback()` configure l'interruption GPIO sur `GPIO_INTR_POSEDGE` ou `GPIO_INTR_NEGEDGE` en conséquence (`hal_esp32s3.c`) -- le filtrage se fait entièrement dans le matériel, le moteur lui-même n'a toujours aucune notion de direction (`scheduler_on_input_event` reste un simple "cet événement est arrivé", par design). En corrigeant ceci, un manque plus fondamental a été trouvé et corrigé au passage : **rien n'appelait `scheduler_on_input_event()` depuis `hal_esp32s3.c`** -- les blocs d'entrée n'auraient jamais réagi sur du vrai matériel, même sans se soucier de la direction du front, alors que tous les tests HAL simulé passaient. Voir [firmware/README.md](../firmware/README.md).

## 11.5 Sortie

Contrairement aux familles précédentes, les trois blocs "Sortie" ont chacun un comportement réellement distinct :

| Bloc | Comportement | Participe à l'état sûr au STOP |
|---|---|---|
| **Sortie numérique** (`DIGITAL_OUTPUT`) | Écrit le niveau choisi (Activé/Désactivé) sur le canal et continue immédiatement -- le niveau reste jusqu'à la prochaine écriture ou jusqu'au STOP/RESET. | Oui |
| **Sortie impulsion** (`PULSE_OUTPUT`) | Émet une impulsion calibrée d'une durée précise (RMT matériel, "armer et laisser faire" -- §6.2 de [06-moteur-de-blocs.md](06-moteur-de-blocs.md)) puis revient seule au repos. Continue immédiatement, ne bloque pas en attendant la fin de l'impulsion. | Non -- revient seule au repos |
| **PWM** (`PWM`) | Signal continu qui oscille au rapport cyclique/fréquence choisis jusqu'à extinction explicite (champ État) -- contrairement à Sortie impulsion, ce n'est pas un coup unique. Décidé le 2026-09-17 : se comporte comme Sortie numérique (champ État, participe à l'état sûr), pas comme une impulsion. | Oui |

⚠️ **Sortie impulsion au-delà de ~32,7 ms** : le périphérique RMT qui porte l'impulsion tronque silencieusement toute durée demandée au-delà de 32767 ticks (µs) -- un gap connu, documenté dans `hal_esp32s3.c`, pas encore corrigé (nécessiterait de chaîner plusieurs symboles RMT, risqué à coder sans carte pour vérifier). Aucun bloc du catalogue actuel (FLASH_TRIGGER 100µs, CAMERA_TRIGGER 5ms, STROBE 50µs) n'approche cette limite.

## 11.6 Spécialisé

Ces six blocs sont des alias directs des blocs "Sortie" génériques ci-dessus -- exactement la même abstraction logicielle sur E/S générique que documentée en §3.3 de [03-architecture-materielle.md](03-architecture-materielle.md), jamais un chemin matériel séparé.

| Bloc | Alias de | Canal par défaut |
|---|---|---|
| **Vanne** (`VALVE`) | Sortie numérique | `OUT 1` |
| **Laser** (`LASER`) | Sortie numérique | `OUT 7` |
| **Solénoïde** (`SOLENOID`) | Sortie numérique | `OUT 2` |
| **Déclencheur flash** (`FLASH_TRIGGER`) | Sortie impulsion | `OUT 5` |
| **Déclencheur caméra** (`CAMERA_TRIGGER`) | Sortie impulsion | `OUT 6` |
| **Stroboscope** (`STROBE`) | Sortie impulsion | `OUT 8` |

Vanne, Laser et Solénoïde sont donc, comme Sortie numérique, des sorties à niveau maintenu (champ État, participent à l'état sûr au STOP). Déclencheur flash, Déclencheur caméra et Stroboscope sont, comme Sortie impulsion, des impulsions calibrées à durée fixe qui reviennent seules au repos.

## 11.7 Champs actuellement sans effet (connu, pas un oubli caché)

Un champ existe encore dans l'interface sans conséquence côté firmware :

- **Mode (Relatif/Absolu)** sur DÉLAI : le compilateur ne lit jamais ce champ ; le délai est toujours relatif à l'instant où le bloc est atteint. Implémenter "Absolu" demande une vraie décision de conception -- par rapport à quelle référence temporelle (l'instant de démarrage de la branche ? du programme entier ?) -- avant d'écrire du code, pour éviter la dérive entre branches parallèles que ce mode est censé éviter (voir [08-synchronisation.md](08-synchronisation.md)).

Le champ **Front (Montant/Descendant)** avait le même statut jusqu'au 2026-09-17 ; il a maintenant un effet réel -- voir §11.4.

## 11.8 Bloc retiré : ANALOG_INPUT

Un bloc "Entrée analogique" a existé dans la palette jusqu'au 2026-09-17, puis a été retiré : il n'a jamais eu d'exécuteur dans `block_registry.c`, donc tout programme l'utilisant aurait été rejeté à la compilation (`TF_COMPILE_UNKNOWN_BLOCK_TYPE`) sans que rien ne le signale avant l'upload. Lire un canal analogique se fait déjà via COMPARE (lecture matérielle directe, §11.2) ou la commande protocole `GET_INPUTS` (§4.4 de [04-protocole-communication.md](04-protocole-communication.md)) -- aucun bloc séparé n'était nécessaire. Même raison que le retrait de VARIABLE (§6.4 de [06-moteur-de-blocs.md](06-moteur-de-blocs.md)) : pas de sémantique définie, pas de consommateur, donc pas de bloc plutôt qu'un comportement inventé.
