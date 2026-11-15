# CLAUDE.md — pc-editor

Guide pour Claude Code dans `pc-editor/`. Contexte projet : `../CLAUDE.md`.

## Rôle

Éditeur de programmes en blocs (graphe orienté) pour TriggerFlow. Il produit un JSON de programme, le montre sur un canevas, et l'envoie au firmware ESP32-S3 par USB CDC (Web Serial). Il n'est jamais dans la boucle temps réel : le firmware exécute le programme seul après l'envoi.

## Commandes

```bash
cd pc-editor
npm install
npm run dev        # serveur Vite
npm run build      # tsc -b puis vite build (typage + build)
npm run lint       # oxlint
npm run preview    # prévisualisation du build
npm test           # tests de l'insertion (node --test, tests/*.test.ts)
npm run tauri -- build --debug --no-bundle   # appli de bureau (src-tauri/)
```

Les tests (`npm test`) couvrent la logique d'insertion de blocs (`src/model/insertion.ts`). L'interface n'a pas de tests automatiques.

## Structure

```
src/App.tsx           état global, connexion, boutons Connecter/Envoyer/Démarrer/Arrêter
src/components/       canevas, palette, panneaux (propriétés, journal, E/S, réglages)
src/model/            modèle de programme et de blocs
src/protocol/         trames CRC-16, commandes, transport Web Serial
src/i18n/             fr.ts (table de traduction) et index.ts (résolveur)
```

Fichiers clés de `src/model/` : `blocks.ts` (catalogue des blocs), `program.ts` (JSON du programme), `channelPools.ts` (listes fermées de canaux par type de bloc), `validate.ts`, `graphAdapter.ts`.

## Règles

- **Noms de blocs et de commandes = identifiants invariants en anglais** (`"DELAY"`, `"VALVE"`, `CONNECT`, `GET_INFO`, `channel`, `duration`). Ne jamais les traduire : ils forment le contrat avec le firmware.
- **`blocks.ts` doit rester aligné sur `firmware/engine/src/block_registry.c`** : noms, `joinCapable`, `valueIns`/`produces_value`. Un bloc ajouté ou supprimé se fait des deux côtés.
- **i18n** : tout texte visible passe par une clé de `src/i18n/fr.ts`. Aucun texte français en dur dans un composant.
- **CRC-16/CCITT-FALSE** (poly 0x1021, init 0xFFFF) : `src/protocol/framing.ts` doit rester identique à `firmware/protocol/src/tf_framing.c`. Ne pas changer de variante sans modifier les deux côtés et revérifier le vecteur de test partagé.
- **Deux représentations** : le JSON (`program.ts`) est la seule source éditée et échangée. L'IR compilée n'existe que dans le firmware. L'éditeur ne lit et n'écrit que du JSON.
- **Version du protocole** : `EXPECTED_PROTOCOL_VERSION` (`src/protocol/commands.ts`) doit correspondre à celle du firmware.
- **Graphe orienté** : ajouter une branche parallèle reste une action visible sur le canevas (`../docs/05-format-programme.md` §5.2).
- **Canaux** : `channelPools.ts` limite le champ « canal » à des listes fermées. Une nouvelle source de broches se justifie par `hardware/docs/BROCHAGE.md`. **Écart connu** : l'en-tête de `channelPools.ts` cite `docs/03-architecture-materielle.md` §3.6 comme source ; cette référence est à remplacer par `hardware/docs/BROCHAGE.md` (non corrigé).

### Travail

- Après chaque modification, lancer `npm run build` et `npm run lint`. Ces commandes ne vérifient pas l'interface : pour tout changement visible, demander à l'utilisateur un essai manuel dans Chrome ou Edge (Web Serial l'exige).
- Pas de nouvelle dépendance npm sans accord de l'utilisateur.
- Commits préfixés `editeur: ` (ex. `editeur: corrige l'annulation après suppression`).

## Ne pas modifier sans en parler

- `src/protocol/framing.ts`, `commands.ts` : contrat binaire et de commandes avec le firmware.
- `src/model/blocks.ts` et `channelPools.ts` : doivent rester alignés sur le firmware et le brochage.
- Noms de blocs et de commandes existants, même pour améliorer un libellé.
- Format du JSON exporté (`program.ts`) : les programmes sauvegardés en dépendent.
- `src/protocol/serialTransport.ts` : un port série n'a qu'un client à la fois.
- Ajout de dépendances npm.

## État honnête

Au 15/11/2026, éditeur 0.2.29. Commits sur la branche `editeur` : voir `git log`. Les modifications de la journée (refonte, moniteur E/S, prises manuelles, icônes, thème) sont à valider et à commiter par l'utilisateur.

- **Testé sur carte** : connexion, envoi et lecture du journal sur le DevKit (14-15/11/2026) ; pause et reprise depuis la page téléphone ; démarrage depuis l'éditeur, points verts réarmés.
- **Vérifié à l'écran** (aperçu, sans carte) : refonte de la barre, de la palette, de la colonne de droite et de la zone du bas ; mode sombre ; icônes et libellés de la barre ; tableau E/S sans connexion.
- **Non testé sur carte** : tableau E/S avec une carte connectée (états lus), prises commandées à la main (`SET_PLUG`), infobulles du chronogramme pendant une séquence réelle, onglet du bas choisi au démarrage.
- **Vérification automatique** : `npm run build`, `npm run lint` et `npm test` (46 tests : insertion, contrat firmware, file de journal, valeurs par défaut). L'interface n'est pas testée automatiquement.
- **Non testé** : la carte V3.
