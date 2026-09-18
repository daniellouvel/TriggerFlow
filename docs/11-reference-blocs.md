# 11. Référence des blocs

Cette référence décrit ce que fait **réellement** chaque bloc du catalogue (`pc-editor/src/model/blocks.ts`, `firmware/engine/src/block_registry.c`), pas ce que son nom pourrait suggérer. Beaucoup de blocs qui semblent différents dans la palette partagent en réalité exactement le même exécuteur firmware — c'est délibéré (§3.3 de [03-architecture-materielle.md](03-architecture-materielle.md) : les blocs spécialisés sont des abstractions logicielles sur des E/S génériques, jamais des chemins matériels séparés), mais ça veut dire qu'il ne faut pas s'attendre à une nuance de comportement entre, par exemple, VALVE et SOLENOID : il n'y en a aucune.

Écrit le 2026-09-17 en vérifiant chaque bloc contre `REGISTRY[]` dans `block_registry.c` -- pas depuis la mémoire de ce que chaque bloc "devrait" faire. Deux écarts réels entre l'interface et le firmware ont été trouvés et corrigés au passage (voir [pc-editor/README.md](../pc-editor/README.md) : bloc ANALOG_INPUT retiré, champs `count`/`threshold`/`duty`/`freq` qui s'exportaient en chaîne). D'autres écarts, moins graves, restent présents et sont documentés ci-dessous plutôt que cachés (§11.7).

## 11.1 Conventions communes

- **Canal (`channel`)** : liste déroulante fermée pour la plupart des blocs depuis le 2026-09-17 (`pc-editor/src/model/channelPools.ts`), limitée au budget de brochage réel de [03-architecture-materielle.md](03-architecture-materielle.md) §3.6 -- voir §11.6 pour le détail par bloc. `PIEZO` reste en texte libre (pas de pool tranché). Pour le firmware, rien n'a changé : deux blocs qui utilisent exactement la même chaîne (comparaison sensible à la casse, `strcmp`) désignent le même canal physique, et le nom lui-même n'a aucune signification particulière -- `"Vanne 1"` ou `"canal_3"` seraient interchangeables si le second était saisi à la main. Longueur maximale : 23 caractères (le firmware tronque silencieusement au-delà, `channel_names[][24]`).
- **Port "in"/"out"** : chaque bloc a un port d'entrée `"in"` (sauf START, qui n'en a pas) et un ou plusieurs ports de sortie. Un bloc à ports nommés (`true`/`false`, `continue`/`done`) suit toujours cet ordre pour la première connexion continuée automatiquement lors d'une insertion sur une liaison (voir [pc-editor/README.md](../pc-editor/README.md)).
- **Point de jonction (`joinCapable`)** : depuis le 2026-09-17, **tout** bloc qui a un port d'entrée accepte plusieurs connexions entrantes (seul START, qui n'a pas de port d'entrée, ne peut pas en recevoir) -- avant cette date, seuls WAIT, PHOTOGATE, LOOP et COUNTER l'acceptaient, un sous-ensemble arbitraire qui forçait à dupliquer des blocs juste pour terminer un embranchement. Pour LOOP/COUNTER, c'est en plus ce qui permet à l'arc de retour de la boucle de reconverger sur le même nœud (voir §11.2) -- une jonction ordinaire attend que toutes les branches soient arrivées, LOOP/COUNTER exécutent plutôt le bloc à chaque arrivée (`counting_gate`).
- **État sûr au STOP (`safeState`)** : uniquement sur les sorties qui maintiennent un niveau (DIGITAL_OUTPUT/VALVE/LASER/SOLENOID/PWM) -- jamais sur une impulsion, qui revient seule au repos une fois le périphérique matériel terminé.
- **Opérandes de valeur (ajoutés le 2026-09-17, unifiés sur "in"/"out" le 2026-09-18)** : réservés à VARIABLE (producteur, `valueOut`) et aux blocs logiques Si/Comparer/Logique/Non (consommateurs, `valueIns`). Il n'existe **plus** de port séparé pour ça -- tout bloc câblé sur l'entrée normale d'un consommateur de valeur devient automatiquement un de ses opérandes, dans l'ordre d'arrivée des connexions. Arité fixe (une entrée : Si/Non/Comparer) ou dynamique (jusqu'à 4 : Logique). Laisser un consommateur de valeur sans aucune entrée câblée est une erreur de compilation stricte (`TF_COMPILE_VALUE_INPUT_COUNT_MISMATCH`) -- contrairement à un port `true`/`false` non câblé, qui reste une impasse légitime. L'ordre producteur-avant-consommateur n'est **pas** vérifié par le compilateur (voir CLAUDE.md) ; une source jamais atteinte vaut 0 par défaut, et l'éditeur affiche un avertissement non bloquant dans ce cas précis (contour pointillé bleu).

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
| **Variable** (`VARIABLE`) | 1 entrée, 1 sortie | Le seul bloc qui *produit* une valeur sans en consommer une. Trois modes (champ Mode) : Constante (une valeur numérique tapée à la main, `variable_literal`), Capturer une entrée numérique (`hal_digital_read` sur le canal choisi), Capturer une entrée analogique (`hal_analog_read`). Capture/stocke une seule fois, à l'instant où le bloc est atteint dans la séquence -- pas un signal continu. Continue normalement vers son port "out" après. |
| **Si** (`IF`) | 1 entrée, 2 sorties (`true`/`false`) | Branche vers `true` si la valeur du bloc câblé sur son entrée (VARIABLE ou un autre bloc logique) est non nulle, `false` sinon -- une seule source acceptée. Jusqu'au 2026-09-17, lisait un canal matériel directement (`hal_digital_read`) ; voir §11.1. |
| **Comparer** (`COMPARE`) | 1 entrée, 2 sorties (`true`/`false`) | Compare la valeur du bloc câblé sur son entrée à un seuil littéral avec l'opérateur choisi (`=`,`≠`,`<`,`>`,`≤`,`≥`). Branche `true` si la comparaison est vraie. Jusqu'au 2026-09-17, lisait un canal analogique directement (`hal_analog_read`). |
| **Logique** (`LOGIC`) | entrées dynamiques (1 à 4), 2 sorties (`true`/`false`) | Un champ Formule choisit le comportement : **ET** (`true` seulement si **toutes** les valeurs des blocs câblés sur son entrée sont non nulles) ou **OU** (`true` si **au moins une** l'est). Le nombre d'opérandes vient du nombre de fils réellement câblés (`value_source_count`), pas d'un champ fixe. Résumé affiché sur le nœud : `E1.E2` (ET) ou `E1+E2` (OU), la notation booléenne standard. **Fusion décidée le 2026-09-18** : jusque-là, Et (`AND`) et Ou (`OR`) étaient deux blocs séparés, mécaniquement identiques à part la formule -- fusionnés en un seul bloc sur demande explicite plutôt que gardés séparés. Un ancien programme utilisant encore `"AND"`/`"OR"` est rejeté (`TF_COMPILE_UNKNOWN_BLOCK_TYPE`), même tolérance que le retrait de TIMER/WAIT. |
| **Non** (`NOT`) | 1 entrée, 2 sorties (`true`/`false`) | `true` si la valeur du bloc câblé sur son entrée est nulle (inverse de SI). |
| **Boucle** (`LOOP`) | 1 entrée (jonction), 2 sorties (`continue`/`done`) | Répète le sous-graphe branché sur `continue` exactement `count` fois, via un vrai arc de retour dans le graphe (pas de bloc VARIABLE, pas de fil porteur de valeur pour compter -- ça reste un compteur interne dédié, décision distincte du câblage de valeur de SI/ET/OU/NON) -- reconnecter la sortie de la dernière étape de la boucle vers l'entrée du bloc BOUCLE lui-même. Compte les arrivées (première entrée **et** chaque retour de boucle), sort vers `done` une fois `count` atteint. |
| **Compteur** (`COUNTER`) | identique à BOUCLE | **Exactement le même exécuteur que BOUCLE, aucune différence.** Un nom différent pour le même mécanisme -- utile pour clarifier l'intention du graphe (« ceci compte des occurrences » vs « ceci répète une séquence »), mais mécaniquement interchangeable. |
| **Convergence** (`MERGE`) | plusieurs entrées (jonction), 1 sortie | Décidé le 2026-09-18, à partir d'un besoin réel (« deux branches Vanne+Délai qui doivent se rejoindre, peu importe laquelle finit en premier »). Contrairement à **tous** les autres blocs à jonction (barrière : attend que **toutes** les branches soient arrivées), Convergence continue dès que **la première** branche arrive -- les arrivées suivantes de la même passe sont silencieusement absorbées, jamais exécutées une seconde fois. Aucun calcul : un pur relais de flux, à ne pas confondre avec Logique (§11.2 ci-dessus), qui calcule une vraie valeur logique à partir de ses opérandes. Résumé affiché sur le nœud : « ≥ 1 », le symbole électrotechnique standard du OU logique, choisi parce que c'est exactement ce que représente ce bloc appliqué au flux d'exécution plutôt qu'à une donnée. |

SI/COMPARER/LOGIQUE/NON/BOUCLE/COMPTEUR utilisent tous le même mécanisme de branchement exclusif : une seule des sorties nommées est prise, jamais les deux (`EXEC_BRANCH`, décidé le 2026-09-16). SI/COMPARER/LOGIQUE/NON exposent en plus leur propre résultat (0/1) (`produces_value`, 2026-09-17) : ils se chaînent entre eux (ex. `NON(Logique(...))`) exactement comme ils consomment la valeur d'un VARIABLE -- en câblant simplement leur sortie prise (`true`/`false`) sur l'entrée du bloc suivant, comme n'importe quelle autre connexion.

**Les sorties à niveau maintenu produisent aussi une valeur, décidé le 2026-09-18** : Sortie numérique/Vanne/Laser/Solénoïde/PWM (§11.5) exposent leur état commandé (0/1 selon Activé/Désactivé) à quiconque les câble sur son entrée, exactement comme SI/LOGIQUE/NON/COMPARER. Cas d'usage réel qui a motivé la décision : « Vanne 1 OU Vanne 2 → déclenche Vanne 3 » -- lire ce qu'un bloc Vanne précis vient de commander, sans passer par un VARIABLE intermédiaire ; il suffit de câbler la sortie de la Vanne directement sur l'entrée de Logique. Même sémantique instantanée que partout ailleurs : la valeur est ce que **ce nœud précis** a commandé la dernière fois qu'il s'est exécuté, pas une relecture matérielle en direct du niveau GPIO -- si un canal a deux nœuds qui l'écrivent (un nœud ON et un nœud OFF, le motif habituel de ce projet), chacun a sa propre valeur séparée ; il n'existe pas de notion unique d'« état actuel du canal » distincte de « qu'a fait ce nœud précis ». Sortie impulsion/Déclencheur flash/Déclencheur caméra/Stroboscope (impulsions ponctuelles) n'en font **pas** partie -- une impulsion n'a pas d'état stable à rapporter.

## 11.3 Temporel

| Bloc | Ce qu'il fait |
|---|---|
| **Délai** (`DELAY`) | Attend la durée indiquée puis continue. Lit l'horloge une fois à l'entrée du bloc, s'arme sur une alarme matérielle (GPTimer), aucune boucle logicielle. |
| **Délai d'expiration** (`TIMEOUT`) | **Toujours le même exécuteur que DÉLAI.** ⚠️ Le nom suggère qu'il pourrait faire la course avec un bloc d'entrée en parallèle (annuler l'attente si le délai expire avant qu'un événement arrive) -- ce n'est **pas encore implémenté**. Une vraie course entre TIMEOUT et une branche d'entrée demanderait une primitive d'ordonnanceur ("annuler un contexte frère") qui n'existe pas encore. Pour l'instant, TIMEOUT se comporte comme un simple délai, rien de plus. |

**Minuteur (`TIMER`), Attente (`WAIT`) et le champ Mode (Relatif/Absolu) de Délai ont été retirés le 2026-09-17 -- pour deux raisons différentes.** TIMER était un doublon strict de DÉLAI (même exécuteur, aucune différence) : une simple redondance dans la palette. Attente, en revanche, était **cassé** : malgré son nom et sa place ici, dans "Temporel", il était câblé côté firmware sur `exec_wait_input` -- le même exécuteur que Cellule photoélectrique (§11.4), qui attend un événement sur un **canal**, pas une durée. L'éditeur ne lui donnait pourtant jamais de champ canal, seulement le champ Durée habituel du groupe "Temporel", qui ne servait donc à rien : tout programme utilisant Attente aurait attendu indéfiniment sur un canal 0 par défaut, sans que rien ne le signale. Retiré plutôt que corrigé, une correction en aurait juste fait un huitième alias de Cellule photoélectrique (§11.4), pas un vrai bloc temporel. Le champ Mode n'a jamais eu d'effet côté firmware (le délai est toujours relatif à l'instant où le bloc est atteint) et s'est révélé inutile en discussion : un délai "absolu" par rapport à un point donné (par ex. Départ) s'obtient déjà en câblant une branche parallèle directement depuis ce point, avec son propre Délai relatif ordinaire, puis en la faisant converger où on veut -- exactement le mécanisme anti-dérive que le moteur utilise déjà pour les branches parallèles (chaque branche lit l'heure une seule fois à l'embranchement, docs/08-synchronisation.md). C'est aussi ce qui a motivé la généralisation des jonctions ci-dessous : cette astuce ne marche que si n'importe quel bloc peut recevoir plusieurs branches convergentes.

**Jonctions généralisées, même jour** : n'importe quel bloc (sauf Départ, qui n'a pas d'entrée) peut désormais recevoir plusieurs connexions entrantes -- avant, seuls Fin/Stop/Attente/Cellule photoélectrique/Boucle/Compteur l'acceptaient, un sous-ensemble arbitraire qui forçait à dupliquer des blocs juste pour terminer un embranchement. La mécanique de jonction (une barrière générique : chaque arrivée est mise en attente sauf la dernière, qui seule exécute réellement le bloc) fonctionne de la même façon pour n'importe quel type de bloc, il n'y avait aucune raison de limiter ça à quelques-uns.

## 11.4 Entrée

| Bloc | Ce qu'il fait |
|---|---|
| **Cellule photoélectrique** (`PHOTOGATE`) | Attend un événement sur le canal (front matériel/ISR), puis continue. |
| **Entrée numérique** (`DIGITAL_INPUT`) | **Même exécuteur.** |
| **Front d'entrée** (`INPUT_EDGE`) | **Même exécuteur.** |
| **Déclencheur externe** (`TRIGGER`) | **Même exécuteur.** |
| **Capteur** (`SENSOR`) | **Même exécuteur.** |
| **Capteur piézo** (`PIEZO`) | **Même exécuteur.** |

Ces six blocs sont **strictement identiques** en comportement : ils attendent un événement sur leur canal puis continuent. Ce qui les distingue dans la palette, c'est uniquement le nom, le canal par défaut et l'icône -- utile pour rendre un graphe lisible ("un signal de PHOTOGATE 1" plutôt qu'un vague "Entrée numérique"), mais ça n'affecte rien côté firmware. (Un septième nom, Attente/`WAIT`, existait ici jusqu'au 2026-09-17 -- retiré, voir §11.3, ce n'était pas un simple huitième alias mais un bloc cassé : il n'avait aucun champ canal côté éditeur alors que le firmware en attendait un.)

Tous acceptent maintenant plusieurs connexions entrantes (`joinCapable`, généralisé le 2026-09-17 -- voir §11.1) -- une jonction où **toutes** les branches convergentes doivent arriver avant de continuer (barrière, [08-synchronisation.md](08-synchronisation.md) §8.3).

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
| **Vanne** (`VALVE`) | Sortie numérique | `Vanne 1` |
| **Laser** (`LASER`) | Sortie numérique | `Sortie 2` |
| **Solénoïde** (`SOLENOID`) | Sortie numérique | `Vanne 2` |
| **Déclencheur flash** (`FLASH_TRIGGER`) | Sortie impulsion | `Flash 1` |
| **Déclencheur caméra** (`CAMERA_TRIGGER`) | Sortie impulsion | `Caméra 1` |
| **Stroboscope** (`STROBE`) | Sortie impulsion | `Flash 2` |

Vanne, Laser et Solénoïde sont donc, comme Sortie numérique, des sorties à niveau maintenu (champ État, participent à l'état sûr au STOP). Déclencheur flash, Déclencheur caméra et Stroboscope sont, comme Sortie impulsion, des impulsions calibrées à durée fixe qui reviennent seules au repos.

**Champ canal en liste fermée, décidé le 2026-09-17** (`pc-editor/src/model/channelPools.ts`) : le champ "canal" de la plupart des blocs n'est plus un texte libre mais une liste déroulante limitée au budget de brochage réel de [03-architecture-materielle.md](03-architecture-materielle.md) §3.6 -- Vanne/Solénoïde partagent un pool de 6 (driver MOSFET dédié, GPIO15-18/21/47), Flash/Stroboscope un pool de 4 (GPIO10-13), Déclencheur caméra 1 seul canal (GPIO14), Laser/Sortie numérique/Sortie impulsion/PWM un pool générique de 8 (expandeur I2C), Photogate 2 (GPIO6-7), Trigger 2 (GPIO8-9, pool dédié distinct de Photogate), et Entrée numérique/Capteur un pool générique de 8. **VARIABLE** (même jour, en mode Capturer) choisit son pool selon son propre champ Mode plutôt que seulement son type -- Capturer une entrée numérique utilise le pool générique de 8, Capturer une entrée analogique le pool analogique de 3 (GPIO1/2/4) ; en mode Constante, le champ canal est masqué (`showIf`), aucun pool ne s'applique. **SI/COMPARER/ET/OU/NON n'ont plus de champ canal du tout** depuis le même jour -- ils lisent une valeur câblée (§11.2), plus un canal matériel direct. **PIEZO reste en texte libre** -- la révision la plus récente de docs/03 (§3.6) ne lui réserve plus de pool dédié (contrairement à l'ancienne §3.2), et aucune décision de repli n'a encore été prise. Ce reste purement côté éditeur : toujours aucun registre de canaux indépendant d'un programme (voir CLAUDE.md) -- le firmware ne voit toujours que les canaux réellement présents dans le programme compilé.

## 11.7 Champs qui étaient sans effet (historique -- aucun ne reste aujourd'hui)

Deux champs ont traversé une période où l'interface les proposait sans que le firmware les lise, tous deux résolus le 2026-09-17 :

- **Front (Montant/Descendant)** sur INPUT_EDGE/PHOTOGATE : a maintenant un effet réel -- voir §11.4.
- **Mode (Relatif/Absolu)** sur DÉLAI : retiré plutôt que corrigé -- voir §11.3, l'usage visé s'obtient déjà par la topologie du graphe (branche parallèle + jonction), pas besoin d'un champ dédié.

## 11.8 Bloc retiré : ANALOG_INPUT

Un bloc "Entrée analogique" a existé dans la palette jusqu'au 2026-09-17, puis a été retiré : il n'a jamais eu d'exécuteur dans `block_registry.c`, donc tout programme l'utilisant aurait été rejeté à la compilation (`TF_COMPILE_UNKNOWN_BLOCK_TYPE`) sans que rien ne le signale avant l'upload. Lire un canal analogique se fait déjà via COMPARE (lecture matérielle directe, §11.2) ou la commande protocole `GET_INPUTS` (§4.4 de [04-protocole-communication.md](04-protocole-communication.md)) -- aucun bloc séparé n'était nécessaire. Même raison que le retrait de VARIABLE (§6.4 de [06-moteur-de-blocs.md](06-moteur-de-blocs.md)) : pas de sémantique définie, pas de consommateur, donc pas de bloc plutôt qu'un comportement inventé.

## 11.9 Bloc retiré : TIMER

Le bloc "Minuteur" (`TIMER`) a été retiré le 2026-09-17 : c'était un alias strict de DÉLAI (même exécuteur `exec_delay`, aucune différence de comportement), qui ne servait qu'à donner un deuxième nom/icône dans la palette pour un délai plus long par défaut. Un programme sauvegardé qui référence encore `"TIMER"` sera désormais rejeté à la compilation (`TF_COMPILE_UNKNOWN_BLOCK_TYPE`) -- utiliser DÉLAI à la place, avec la durée souhaitée.

## 11.10 Bloc retiré : WAIT

Le bloc "Attente" (`WAIT`) a été retiré le même jour, mais pour une raison différente de TIMER : ce n'était pas un simple doublon, c'était **cassé**. Placé dans la palette sous "Temporel" avec un champ Durée, il était en réalité câblé côté firmware sur `exec_wait_input` (le même exécuteur que Cellule photoélectrique, §11.4) -- un bloc qui attend un événement sur un **canal**, sans aucun rapport avec une durée. L'éditeur ne lui donnait jamais de champ canal ; tout programme l'utilisant aurait donc attendu sur un canal 0 par défaut, indéfiniment, en ignorant silencieusement la durée affichée. Personne n'a signalé ce bug avant ce retrait -- probablement parce que personne n'avait encore utilisé ce bloc dans un programme réel. Un programme sauvegardé qui référence encore `"WAIT"` sera rejeté à la compilation (`TF_COMPILE_UNKNOWN_BLOCK_TYPE`) -- utiliser DÉLAI (pour une vraie attente temporelle) ou Cellule photoélectrique/Entrée numérique (pour un vrai événement) à la place.
