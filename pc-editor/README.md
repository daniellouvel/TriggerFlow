# TriggerFlow — éditeur de blocs (Phase 2)

Implémentation réelle de l'éditeur décrit dans [docs/06-moteur-de-blocs.md](../docs/06-moteur-de-blocs.md) §6.1, à partir de la maquette statique [docs/mockups/block-editor-preview.html](../docs/mockups/block-editor-preview.html). Vite + React + TypeScript + [React Flow](https://reactflow.dev/) (`@xyflow/react`).

## Lancer

```bash
npm install
npm run dev
```

## Choix et où ils sont documentés

- **Modèle de données = format de programme.** Le canevas ne stocke rien de plus que ce que `src/model/program.ts` décrit ; `src/model/graphAdapter.ts` fait l'aller-retour avec les nœuds/arêtes React Flow. Voir [docs/05-format-programme.md](../docs/05-format-programme.md) et [docs/06](../docs/06-moteur-de-blocs.md) §6.1.
- **Catalogue de blocs orienté données** (`src/model/blocks.ts`) : ajouter un bloc = ajouter une entrée, jamais un `switch` dans un composant.
- **Orientation verticale** (haut → bas), branches parallèles en colonnes côte à côte — préférence explicite de l'utilisateur, à ne pas confondre avec l'orientation horizontale de la première maquette statique.
- **Ajout de branche parallèle explicite** : chaque port de sortie affiche un bouton "+" qui crée immédiatement une nouvelle branche depuis ce port (`BlockNode.tsx`, `App.tsx#handleAddBranch`). Ce n'est pas seulement permis par le modèle de données, c'est une action visible sur le canevas.
- **Insertion dans une liaison existante** : déposer un bloc de la palette directement sur une liaison (pas sur le canevas vide) coupe cette liaison et insère le bloc entre les deux nœuds (`App.tsx#findEdgeUnderPoint`/`onDrop`). Uniquement pour les blocs à un port d'entrée et un port de sortie génériques (pas les blocs à ports nommés comme IF/COMPARER) -- pour les autres, le dépôt crée un nœud libre comme avant.
- **Suppression d'une liaison** : chaque liaison affiche un petit bouton "×" à mi-chemin (`BlockEdge.tsx`).
- **Suppression d'un bloc = reconnexion automatique** : si le bloc supprimé n'a qu'un seul prédécesseur et qu'un seul successeur (un maillon simple, pas un point de jonction/fan-out), le prédécesseur et le successeur sont reconnectés directement (`App.tsx#deleteNode`). Dans le cas ambigu (plusieurs entrées/sorties), rien n'est reconnecté automatiquement.
- **Menu contextuel (clic droit) sur un bloc** : Dupliquer / Ajouter une branche parallèle / Supprimer (`ContextMenu.tsx`).
- **Jonctions visibles** : un nœud avec plusieurs connexions entrantes affiche un badge ⋈ et refuse d'accepter une connexion entrante additionnelle si son type n'est pas `joinCapable` ([docs/08-synchronisation.md](../docs/08-synchronisation.md) §8.3, validé par `isValidConnection` dans `App.tsx`).
- **i18n** : tout texte affiché passe par `t()` (`src/i18n/`), une seule table `fr.ts` pour l'instant ([docs/10-internationalisation.md](../docs/10-internationalisation.md)).
- **Export/Import** : bouton "Exporter le programme" télécharge un `.tfprog` (JSON conforme au schéma) ; "Importer un programme" recharge un fichier. Aucune connexion série/USB réelle encore (Phase 4).

## Ce qui n'est pas encore fait

- Pas de connexion au protocole PC↔ESP32 ([docs/04](../docs/04-protocole-communication.md)) : upload/start/stop/monitoring sont hors scope de cette étape.
- Moniteur d'E/S en direct (présent dans la maquette statique) pas encore reporté dans l'app réelle — dépend de la Phase 4.
- Undo/redo est fonctionnel mais basique (une pile de snapshots, pas d'agrégation des frappes clavier consécutives dans un champ numérique).
- Sélection multiple (shift-clic) : pas encore fiable -- vérifié rapidement, ne sélectionne qu'un nœud à la fois pour l'instant. À reprendre (configuration React Flow `multiSelectionKeyCode`/box-select).
- Les blocs à ports nommés (IF, COMPARER, COMPTEUR) ne supportent pas encore l'insertion dans une liaison existante (§ ci-dessus) -- la sémantique de "quel port continue la chaîne" n'est pas définie.
- Validation de graphe (nœuds inaccessibles depuis START, cycles non voulus — [docs/05](../docs/05-format-programme.md) §5.4) pas encore implémentée à l'édition.
- Pas encore packagé en application de bureau (Tauri) — tourne pour l'instant comme app web via `npm run dev`. Le choix de Tauri reste celui recommandé dans docs/06 §6.1 ; le portage attend l'installation d'un toolchain Rust dans l'environnement de dev.
