import type { ProgramFile } from "./program.ts";

/**
 * Comparaison entre le programme de l'écran et celui de la carte (2026-11-13).
 *
 * La carte exécute ce qu'elle a reçu ; elle ne connaît ni les positions des
 * blocs ni leurs noms et couleurs (présentation seulement, voir
 * ProgramNode.ui). Deux programmes sont donc « les mêmes » s'ils ont les
 * mêmes blocs, les mêmes paramètres et les mêmes liens, quelle que soit leur
 * disposition sur le canevas.
 */
export function programFingerprint(program: Pick<ProgramFile, "nodes" | "connections" | "flashes" | "valves">): string {
  const nodes = program.nodes.map((n) => ({ id: n.id, type: n.type, params: n.params }));
  const connections = program.connections.map((c) => ({ from: c.from, to: c.to }));
  return JSON.stringify({
    nodes,
    connections,
    flashes: program.flashes ?? null,
    valves: program.valves ?? null,
  });
}
