# 10. Internationalisation (i18n)

## 10.1 Principe

**Français en priorité pour cette version**, mais **aucun texte affiché à l'utilisateur ne doit être codé en dur** dans le code du GUI — chaque texte passe par une clé de traduction résolue via une table de ressources, dès la Phase 2, même s'il n'existe qu'un seul fichier de langue pour l'instant. Objectif : ajouter une langue plus tard = ajouter un fichier de ressources, jamais toucher au code des composants.

## 10.2 Ce qui est concerné, et ce qui ne l'est pas

Distinction essentielle, pour ne pas confondre texte utilisateur et identifiants machine :

| Concerné par l'i18n (texte affiché) | **Non** concerné (identifiants stables, machine-à-machine) |
|---|---|
| Libellés de blocs dans la palette et sur le canevas ("Délai", "Vanne", "Attente") | `type` JSON des nœuds (`"DELAY"`, `"VALVE"`, `"WAIT_INPUT"` — voir [05-format-programme.md](05-format-programme.md)) |
| Labels des champs de configuration ("Durée", "Canal de sortie", "Mode") | Noms de paramètres JSON (`duration`, `channel`, `unit`) |
| Messages d'erreur/validation de l'éditeur | Codes d'erreur/commandes du protocole (`CONNECT`, `GET_INFO`, `UPLOAD_PROGRAM` — voir [04-protocole-communication.md](04-protocole-communication.md)) |
| Aide contextuelle, tooltips, journal affiché dans le GUI | Types d'événements du journal binaire échangé sur le protocole |

Le format de programme et le protocole restent des **contrats techniques en anglais invariant** : les traduire casserait la compatibilité et n'apporte aucune valeur (ils ne sont jamais lus tels quels par l'utilisateur final — le GUI les traduit à l'affichage).

## 10.3 Mécanisme côté GUI (PC)

Chaque type de bloc ([06-moteur-de-blocs.md](06-moteur-de-blocs.md) §6.4, `BlockDescriptor`) porte déjà un identifiant machine stable (`type_name`, ex. `"DELAY"`). On lui associe une **clé de traduction distincte**, jamais le `type_name` lui-même utilisé comme texte affiché :

```json
// resources/fr.json
{
  "block.DELAY.label": "Délai",
  "block.DELAY.field.duration": "Durée",
  "block.DELAY.field.mode": "Mode",
  "block.DELAY.mode.relative": "Relatif",
  "block.DELAY.mode.absolute": "Absolu",
  "block.VALVE.label": "Vanne",
  "block.FLASH_TRIGGER.label": "Déclencheur flash",
  "panel.properties.title": "Propriétés du bloc",
  "panel.io.title": "Entrées / Sorties",
  "panel.io.manual_mode": "Mode manuel (test E/S hors séquence)",
  "toolbar.run.start": "Démarrer",
  "toolbar.run.stop": "Arrêter",
  "error.upload.invalid_graph": "Le graphe contient un nœud inaccessible depuis START."
}
```

- Une seule table par langue, clé → texte. Aucune logique dans le fichier de ressources, uniquement du texte.
- Le composant GUI ne référence **que** la clé (`t("block.DELAY.label")`), jamais une chaîne littérale.
- `fr.json` est la seule table remplie pour cette version ; `en.json` (ou autres) pourra être ajouté plus tard sans modification du code des composants — juste un sélecteur de langue dans les préférences et un fichier de ressources supplémentaire.
- Les clés manquantes dans une langue future doivent retomber explicitement sur le français (langue de référence), jamais sur une clé brute affichée à l'écran.

## 10.4 Ce qui reste hors scope pour l'instant

- Le firmware ESP32 n'a pas de texte destiné à un humain non technique : ses logs de debug ([09-strategie-test-timing.md](09-strategie-test-timing.md)) restent en anglais technique/horodatages bruts, traduits/formatés uniquement à l'affichage côté GUI si besoin. Pas de couche i18n côté firmware.
- La maquette actuelle ([docs/mockups/block-editor-preview.html](mockups/block-editor-preview.html)) contient du texte français codé en dur — acceptable pour une maquette de démonstration rapide, mais l'implémentation réelle de l'éditeur (Phase 2) doit suivre le pattern clé→texte décrit ici dès le départ, pas en correction ultérieure.
