import type { ProgramFile } from "./program";

/**
 * Séquence "deux vannes" (docs/03-architecture-materielle.md §4,
 * docs/08-synchronisation.md §8.3) -- chargée par défaut au démarrage de
 * l'éditeur pour ouvrir l'app dans un état de travail réaliste plutôt que
 * sur un canevas vide. Disposition verticale : START en haut, les deux
 * branches en colonnes côte à côte.
 *
 * Adapté le 2026-09-18 pour la refonte "schéma logique" : le nœud 8 était
 * un PHOTOGATE utilisé comme point de JONCTION -- il attendait que les
 * deux branches Vanne (4 et 7) aient fini avant de continuer, sans même
 * lire l'état réel de la cellule. Exactement le genre d'ambiguïté que le
 * nouveau modèle élimine : un bloc "entrée physique" ne peut plus être
 * un point de convergence de flux, ses deux rôles n'étaient jamais censés
 * se confondre. Traduit ici littéralement -- le Flash se déclenche
 * maintenant directement sur le front du photogate, plus sur la fin des
 * deux vannes. Composer "attend ces deux branches ET le photogate" dans
 * le nouveau modèle demande un vrai bloc ET combinant plusieurs signaux
 * -- pas encore défini, à trancher pendant la refonte plutôt que deviné
 * ici. */
export const TWO_VALVE_EXAMPLE: ProgramFile = {
  version: 1,
  name: "water_drop_two_valves",
  metadata: { created: "2026-09-16T00:00:00Z" },
  nodes: [
    { id: 1, type: "START", params: {}, position: { x: 320, y: 20 } },
    { id: 2, type: "VALVE", params: { channel: "Vanne 1", state: "on" }, position: { x: 140, y: 130 } },
    { id: 3, type: "DELAY", params: { duration: 20, unit: "ms" }, position: { x: 140, y: 240 } },
    { id: 4, type: "VALVE", params: { channel: "Vanne 1", state: "off" }, position: { x: 140, y: 350 } },
    { id: 5, type: "VALVE", params: { channel: "Vanne 2", state: "on" }, position: { x: 500, y: 130 } },
    { id: 6, type: "DELAY", params: { duration: 35, unit: "ms" }, position: { x: 500, y: 240 } },
    { id: 7, type: "VALVE", params: { channel: "Vanne 2", state: "off" }, position: { x: 500, y: 350 } },
    { id: 8, type: "INPUT", params: { type: "photogate", channel: "Entrée 1", front: "rising" }, position: { x: 320, y: 460 } },
    { id: 9, type: "DELAY", params: { duration: 8.25, unit: "ms" }, position: { x: 320, y: 570 } },
    { id: 10, type: "FLASH_TRIGGER", params: { channel: "Flash 1", duration: 100, unit: "us" }, position: { x: 320, y: 680 } },
  ],
  connections: [
    { from: { node: 1, port: "out" }, to: { node: 2, port: "in" } },
    { from: { node: 1, port: "out" }, to: { node: 5, port: "in" } },
    { from: { node: 2, port: "out" }, to: { node: 3, port: "in" } },
    { from: { node: 3, port: "out" }, to: { node: 4, port: "in" } },
    { from: { node: 5, port: "out" }, to: { node: 6, port: "in" } },
    { from: { node: 6, port: "out" }, to: { node: 7, port: "in" } },
    /* Plus de connexions ENTRANTES vers le nœud 8 -- INPUT n'a pas de
     * port "in" (voir le commentaire d'en-tête). */
    { from: { node: 8, port: "out" }, to: { node: 9, port: "in" } },
    { from: { node: 9, port: "out" }, to: { node: 10, port: "in" } },
  ],
};

/**
 * Programme de départ d'un nouveau canevas (2026-11-06) : un Départ relié à
 * une Fin, pour partir d'une chaîne valide. Utilisé au premier lancement (sans
 * brouillon) et par « Nouveau programme ».
 */
export const NEW_PROGRAM_FILE: ProgramFile = {
  version: 1,
  name: "programme",
  nodes: [
    { id: 1, type: "START", params: {}, position: { x: 200, y: 40 } },
    { id: 2, type: "END", params: {}, position: { x: 200, y: 200 } },
  ],
  connections: [{ from: { node: 1, port: "out" }, to: { node: 2, port: "in" } }],
};
