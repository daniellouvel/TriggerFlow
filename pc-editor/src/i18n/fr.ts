/**
 * Table de ressources française (docs/10-internationalisation.md §10.3).
 * Seule cette table existe pour l'instant -- ajouter une langue plus tard
 * = ajouter un fichier du même type, sans toucher aux composants.
 */
export const fr: Record<string, string> = {
  "app.title": "TriggerFlow",
  "app.unsaved": "Non enregistré",

  "category.control": "Contrôle",
  "category.time": "Temporel",
  "category.input": "Entrée",
  "category.output": "Sortie",
  "category.special": "Spécialisé",

  "block.START": "Départ",
  "block.STOP": "Stop",
  "block.END": "Fin",
  "block.LOOP": "Boucle",
  "block.COUNTER": "Compteur",
  "block.VARIABLE": "Variable",
  "block.IF": "Si",
  "block.COMPARE": "Comparer",
  "block.AND": "Et",
  "block.OR": "Ou",
  "block.NOT": "Non",

  "block.DELAY": "Délai",
  "block.TIMER": "Minuteur",
  "block.WAIT": "Attente",
  "block.PULSE": "Impulsion",
  "block.TIMEOUT": "Délai d'expiration",

  "block.DIGITAL_INPUT": "Entrée numérique",
  "block.ANALOG_INPUT": "Entrée analogique",
  "block.INPUT_EDGE": "Front d'entrée",
  "block.PHOTOGATE": "Cellule photoélectrique",
  "block.PIEZO": "Capteur piézo",
  "block.TRIGGER": "Déclencheur externe",
  "block.SENSOR": "Capteur",

  "block.DIGITAL_OUTPUT": "Sortie numérique",
  "block.PULSE_OUTPUT": "Sortie impulsion",
  "block.PWM": "PWM",

  "block.VALVE": "Vanne",
  "block.FLASH_TRIGGER": "Déclencheur flash",
  "block.CAMERA_TRIGGER": "Déclencheur caméra",
  "block.LASER": "Laser",
  "block.SOLENOID": "Solénoïde",
  "block.STROBE": "Stroboscope",

  "field.duration": "Durée",
  "field.channel": "Canal",
  "field.mode": "Mode",
  "field.mode.relative": "Relatif",
  "field.mode.absolute": "Absolu",
  "field.state": "État",
  "field.state.on": "Activé",
  "field.state.off": "Désactivé",
  "field.edge": "Front",
  "field.edge.rising": "Montant",
  "field.edge.falling": "Descendant",
  "field.count": "Nombre d'itérations",
  "field.target": "Valeur cible",
  "field.name": "Nom",
  "field.duty": "Rapport cyclique (%)",
  "field.freq": "Fréquence (Hz)",

  "panel.palette.title": "Blocs",
  "panel.properties.title": "Propriétés du bloc",
  "panel.properties.empty": "Sélectionnez un bloc sur le canevas pour voir ses propriétés.",
  "panel.properties.node_id": "Nœud",

  "action.add_branch": "Ajouter une branche parallèle",
  "action.auto_layout": "Ranger",
  "action.delete": "Supprimer",
  "action.duplicate": "Dupliquer",
  "action.export": "Exporter le programme",
  "action.import": "Importer un programme",
  "action.undo": "Annuler",
  "action.redo": "Rétablir",

  "graph.join_hint": "Point de jonction : attend {count} branches",
  "graph.node_count": "{nodes} blocs · {connections} connexions",

  "error.import_failed": "Fichier de programme invalide.",
  "validation.unreachable": "{count} bloc(s) inaccessible(s) depuis Départ",
  "validation.illegal_cycle": "{count} bloc(s) dans une boucle non explicite",
};
