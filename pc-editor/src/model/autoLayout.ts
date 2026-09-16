import dagre from "@dagrejs/dagre";
import type { Edge } from "@xyflow/react";
import type { BlockNode } from "./graphAdapter";

/**
 * Réorganisation automatique du graphe entier ("Ranger", demande
 * utilisateur du 2026-09-16) : recalcule toutes les positions avec un
 * algorithme de placement en couches, orienté haut → bas (préférence
 * utilisateur, voir docs/08-synchronisation.md), qui place naturellement
 * les branches parallèles en colonnes côte à côte et fait converger les
 * jonctions -- exactement la disposition déjà utilisée dans l'exemple par
 * défaut, mais recalculée pour n'importe quel graphe.
 */

const DEFAULT_WIDTH = 170;
const DEFAULT_HEIGHT = 80;

export function autoLayout(nodes: BlockNode[], edges: Edge[]): BlockNode[] {
  const g = new dagre.graphlib.Graph();
  g.setGraph({ rankdir: "TB", nodesep: 60, ranksep: 90, marginx: 40, marginy: 40 });
  g.setDefaultEdgeLabel(() => ({}));

  for (const n of nodes) {
    g.setNode(n.id, {
      width: n.measured?.width ?? DEFAULT_WIDTH,
      height: n.measured?.height ?? DEFAULT_HEIGHT,
    });
  }
  for (const e of edges) {
    g.setEdge(e.source, e.target);
  }

  dagre.layout(g);

  return nodes.map((n) => {
    const placed = g.node(n.id);
    if (!placed) return n;
    // dagre gives the node's center; React Flow positions are top-left.
    return {
      ...n,
      position: { x: placed.x - placed.width / 2, y: placed.y - placed.height / 2 },
    };
  });
}
