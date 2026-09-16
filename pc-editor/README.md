# TriggerFlow — éditeur de blocs (Phase 2)

Implémentation réelle de l'éditeur décrit dans [docs/06-moteur-de-blocs.md](../docs/06-moteur-de-blocs.md) §6.1, à partir de la maquette statique [docs/mockups/block-editor-preview.html](../docs/mockups/block-editor-preview.html). Vite + React + TypeScript + [React Flow](https://reactflow.dev/) (`@xyflow/react`).

## Lancer

```bash
npm install
npm run dev
```

## Choix et où ils sont documentés

- **Modèle de données = format de programme.** Le canevas ne stocke rien de plus que ce que `src/model/program.ts` décrit ; `src/model/graphAdapter.ts` fait l'aller-retour avec les nœuds/arêtes React Flow. Voir [docs/05-format-programme.md](../docs/05-format-programme.md) et [docs/06](../docs/06-moteur-de-blocs.md) §6.1.
- **Catalogue de blocs orienté données** (`src/model/blocks.ts`) : ajouter un bloc = ajouter une entrée, jamais un `switch` dans un composant. Les champs de IF/COMPARER/ET/OU/NON/BOUCLE/COMPTEUR reflètent exactement ce que le compilateur firmware attend (`channel`, `channelB`, `operator` avec les jetons canoniques `eq/ne/lt/gt/le/ge`, `threshold`, `count`) -- décisions du 2026-09-16 : conditions branchées sur lecture matérielle directe, pas de fils porteurs de valeur ; BOUCLE/COMPTEUR répètent via un vrai arc de retour dans le graphe, pas de bloc VARIABLE séparé (voir [firmware/README.md](../firmware/README.md)). Le bloc VARIABLE a été retiré de la palette tant qu'aucun mécanisme ne le consomme.
- **"État au STOP"** (`safeState`, défaut désactivé) sur VANNE/LASER/SOLÉNOÏDE/SORTIE NUMÉRIQUE/**PWM** : ce que `STOP`/`RESET` force ce canal à devenir (décidé le 2026-09-16, voir [firmware/protocol/README.md](../firmware/protocol/README.md)). Absent des blocs à impulsion (Déclencheur flash, Stroboscope...) qui reviennent seuls au repos.
- **PWM = sortie à niveau maintenu, pas une impulsion** (décidé le 2026-09-17) : contrairement à Déclencheur flash/Stroboscope, un signal PWM oscille en continu jusqu'à extinction -- le bloc a donc un champ État (on/off) et un champ État au STOP comme VANNE/SORTIE NUMÉRIQUE, en plus de Rapport cyclique (%) et Fréquence (Hz). Voir [firmware/README.md](../firmware/README.md) pour l'implémentation matérielle (MCPWM) côté firmware.
- **Orientation verticale** (haut → bas), branches parallèles en colonnes côte à côte — préférence explicite de l'utilisateur, à ne pas confondre avec l'orientation horizontale de la première maquette statique.
- **Ajout de branche parallèle explicite** : chaque port de sortie affiche un bouton "+" qui crée immédiatement une nouvelle branche depuis ce port (`BlockNode.tsx`, `App.tsx#handleAddBranch`). Ce n'est pas seulement permis par le modèle de données, c'est une action visible sur le canevas.
- **Insertion dans une liaison existante** : couper une liaison et insérer un bloc entre les deux nœuds, que ce bloc vienne d'être déposé depuis la palette (`onDrop`) ou qu'il soit déjà sur le canevas et qu'on le fasse glisser sur la liaison (`onNodeDragStop` -- seulement s'il n'a encore aucune connexion, pour ne pas perturber un bloc câblé ailleurs). Les deux chemins partagent `App.tsx#findEdgeUnderPoint`/`spliceIntoEdge`. Pour un bloc à ports nommés (IF/COMPARER/COMPTEUR), le **premier port de sortie déclaré** (ex. `true` pour IF) continue la chaîne ; les autres ports restent à câbler manuellement — convention simple, pas une règle du format lui-même.
- **Suppression d'une liaison** : chaque liaison affiche un petit bouton "×" à mi-chemin (`BlockEdge.tsx`).
- **Suppression d'un bloc = reconnexion automatique** : si le bloc supprimé n'a qu'un seul prédécesseur et qu'un seul successeur (un maillon simple, pas un point de jonction/fan-out), le prédécesseur et le successeur sont reconnectés directement (`App.tsx#deleteNode`). Dans le cas ambigu (plusieurs entrées/sorties), rien n'est reconnecté automatiquement.
- **Menu contextuel (clic droit) sur un bloc** : Dupliquer / Ajouter une branche parallèle / Supprimer (`ContextMenu.tsx`).
- **Jonctions visibles** : un nœud avec plusieurs connexions entrantes affiche un badge ⋈ et refuse d'accepter une connexion entrante additionnelle si son type n'est pas `joinCapable` ([docs/08-synchronisation.md](../docs/08-synchronisation.md) §8.3, validé par `isValidConnection` dans `App.tsx`).
- **Validation de graphe** (`src/model/validate.ts`) : nœuds inaccessibles depuis START (bordure pointillée grisée + bannière) et cycles non explicites -- un cycle n'est légitime que s'il passe par un bloc LOOP/COUNTER, sinon tous ses nœuds sont signalés en rouge (docs/05 §5.4, docs/06 §6.1).
- **Sélection multiple** : shift/ctrl/cmd-clic pour ajouter à la sélection, `Backspace`/`Delete` supprime tout ce qui est sélectionné.
- **i18n** : tout texte affiché passe par `t()` (`src/i18n/`), une seule table `fr.ts` pour l'instant ([docs/10-internationalisation.md](../docs/10-internationalisation.md)).
- **Export/Import** : bouton "Exporter le programme" télécharge un `.tfprog` (JSON conforme au schéma) ; "Importer un programme" recharge un fichier.
- **"Ranger"** : recalcule automatiquement la position de tous les blocs (algorithme de placement en couches [`@dagrejs/dagre`](https://github.com/dagrejs/dagre), `src/model/autoLayout.ts`) -- toujours haut → bas, branches parallèles en colonnes. Une passe supplémentaire (`alignPortOrder`) réordonne les sous-arbres d'un nœud à ports nommés (continue/done, true/false) pour qu'ils restent dans le même ordre gauche→droite que les ports eux-mêmes -- dagre minimise les croisements globalement mais ignore l'ordre fixe des ports de `BlockNode`, ce qui pouvait sinon en recréer un (signalé par l'utilisateur le 2026-09-17). Utile après un import, ou pour nettoyer un canevas devenu désordonné à force d'éditions manuelles ; ne change rien au graphe lui-même, seulement les positions.

## Protocole (Phase 4)

`src/protocol/framing.ts` et `commands.ts` réimplémentent le même format binaire que le firmware ([firmware/protocol/](../firmware/protocol/)) -- même CRC16 (CRC-16/CCITT-FALSE), vérifié par le même vecteur de test connu que côté C.

**Transport Web Serial réel câblé le 2026-09-17** (`src/protocol/serialTransport.ts`) : `SerialTransport` ouvre un vrai port série (`navigator.serial.requestPort`), encadre/décode les trames en continu (resynchronisation en supprimant un octet à la fois sur trame invalide, docs/04 §4.3), et fait correspondre chaque réponse à sa requête via une file FIFO (un seul échange en vol à la fois -- vrai pour toutes les commandes synchrones du protocole). Boutons "Connecter"/"Déconnecter"/"Envoyer au contrôleur"/▶/■ dans la barre d'outils (`App.tsx`), avec une pastille d'état (non connecté/connexion/connecté/communication). **Jamais testé contre un vrai ESP32-S3** -- pas de carte de référence disponible encore ; le code de connexion/trame lui-même est réel, il n'y a simplement personne en face pour répondre. `webSerial.d.ts` fournit les déclarations TypeScript ambiantes minimales (Web Serial n'est pas dans le lib DOM par défaut).

**Moniteur d'E/S en direct et journal d'exécution portés depuis la maquette statique, même jour** (`IoMonitorPanel.tsx`/`LogPanel.tsx`) : bascule "Mode manuel", onglets Entrées/Sorties, `GET_INPUTS` sondé toutes les 700 ms tant que le mode manuel est actif, `SET_OUTPUT` sur bascule (refusé par le firmware pendant une séquence active), `GET_LOG` sur clic "Rafraîchir" (pas de flux, juste une lecture à la demande -- cohérent avec la simplification du 2026-09-17 dans docs/04 §4.4). La liste des canaux vient du graphe chargé dans l'éditeur (`src/model/channels.ts`, qui reproduit à la main les mêmes règles de classification que `tf_program_compiler.c`) plutôt que du contrôleur, car il n'existe pas de commande GET_CHANNELS sur le fil.

**Undo/redo agrège les frappes clavier consécutives, ajouté le 2026-09-17** : modifier un champ pousse une seule entrée sur la pile d'annulation (l'état juste avant la première frappe), pas une par frappe -- `App.tsx#activeEditRef` suit le champ en cours d'édition et ne pousse une nouvelle entrée que si le nœud ou la clé change ; changer la sélection réinitialise ce suivi.

## Ce qui n'est pas encore fait

- Vérification du transport Web Serial, du moniteur d'E/S et du journal contre un vrai ESP32-S3 (voir ci-dessus).
- Pas encore packagé en application de bureau (Tauri) — tourne pour l'instant comme app web via `npm run dev`. Le choix de Tauri reste celui recommandé dans docs/06 §6.1 ; le portage attend l'installation d'un toolchain Rust dans l'environnement de dev.
