import type { ProgramFile } from "./program";

/**
 * Séquence "deux vannes" (docs/03-architecture-materielle.md §4,
 * docs/08-synchronisation.md §8.3) -- chargée par défaut au démarrage de
 * l'éditeur pour ouvrir l'app dans un état de travail réaliste plutôt que
 * sur un canevas vide. Disposition verticale : START en haut, les deux
 * branches en colonnes côte à côte, jonction sur PHOTOGATE.
 */
export const TWO_VALVE_EXAMPLE: ProgramFile = {
  version: 1,
  name: "water_drop_two_valves",
  metadata: { created: "2026-09-16T00:00:00Z" },
  nodes: [
    { id: 1, type: "START", params: {}, position: { x: 320, y: 20 } },
    { id: 2, type: "VALVE", params: { channel: "OUT 1", state: "on" }, position: { x: 140, y: 130 } },
    { id: 3, type: "DELAY", params: { duration: 20, unit: "ms", mode: "relative" }, position: { x: 140, y: 240 } },
    { id: 4, type: "VALVE", params: { channel: "OUT 1", state: "off" }, position: { x: 140, y: 350 } },
    { id: 5, type: "VALVE", params: { channel: "OUT 2", state: "on" }, position: { x: 500, y: 130 } },
    { id: 6, type: "DELAY", params: { duration: 35, unit: "ms", mode: "relative" }, position: { x: 500, y: 240 } },
    { id: 7, type: "VALVE", params: { channel: "OUT 2", state: "off" }, position: { x: 500, y: 350 } },
    { id: 8, type: "PHOTOGATE", params: { channel: "PHOTOGATE 1", edge: "rising" }, position: { x: 320, y: 460 } },
    { id: 9, type: "DELAY", params: { duration: 8.25, unit: "ms", mode: "relative" }, position: { x: 320, y: 570 } },
    { id: 10, type: "FLASH_TRIGGER", params: { channel: "OUT 5", duration: 100, unit: "us" }, position: { x: 320, y: 680 } },
  ],
  connections: [
    { from: { node: 1, port: "out" }, to: { node: 2, port: "in" } },
    { from: { node: 1, port: "out" }, to: { node: 5, port: "in" } },
    { from: { node: 2, port: "out" }, to: { node: 3, port: "in" } },
    { from: { node: 3, port: "out" }, to: { node: 4, port: "in" } },
    { from: { node: 5, port: "out" }, to: { node: 6, port: "in" } },
    { from: { node: 6, port: "out" }, to: { node: 7, port: "in" } },
    { from: { node: 4, port: "out" }, to: { node: 8, port: "in" } },
    { from: { node: 7, port: "out" }, to: { node: 8, port: "in" } },
    { from: { node: 8, port: "out" }, to: { node: 9, port: "in" } },
    { from: { node: 9, port: "out" }, to: { node: 10, port: "in" } },
  ],
};
