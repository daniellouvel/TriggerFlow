import dagre from "@dagrejs/dagre";
import type { Edge } from "@xyflow/react";
import type { BlockNode } from "./graphAdapter";
import { BLOCK_BY_TYPE } from "./blocks.ts";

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

type Pos = { x: number; y: number };

function collectSubtree(nodeId: string, edges: Edge[]): Set<string> {
  const visited = new Set<string>();
  const stack = [nodeId];
  while (stack.length) {
    const id = stack.pop()!;
    if (visited.has(id)) continue;
    visited.add(id);
    for (const e of edges) {
      if (e.source === id) stack.push(e.target);
    }
  }
  return visited;
}

/** Après le placement en couches de dagre, réordonne les sous-arbres pour
 * qu'un nœud à ports nommés (ex. continue/done, true/false) ait ses
 * branches dans le même ordre gauche→droite que ses ports affichés --
 * dagre minimise les croisements globalement mais ne connaît rien des
 * ports fixes de `BlockNode`, donc l'ordre qu'il choisit peut très bien
 * les croiser quand même (signalé par l'utilisateur le 2026-09-17). On
 * échange des sous-arbres entiers, jamais les seuls nœuds directs, pour
 * ne pas casser leur mise en page interne ; on n'échange rien si les deux
 * sous-arbres se rejoignent quelque part (trop risqué). */
function alignPortOrder(nodes: BlockNode[], edges: Edge[], positions: Map<string, Pos>) {
  for (const n of nodes) {
    const ports = BLOCK_BY_TYPE[n.data.blockType]?.outPorts;
    if (!ports || ports.length < 2) continue;

    const children = ports
      .map((port) => edges.find((e) => e.source === n.id && e.sourceHandle === port)?.target)
      .filter((id): id is string => id !== undefined);

    for (let i = 0; i < children.length - 1; i++) {
      for (let j = i + 1; j < children.length; j++) {
        const a = children[i];
        const b = children[j];
        const posA = positions.get(a);
        const posB = positions.get(b);
        if (!posA || !posB || posA.x <= posB.x) continue; // déjà dans le bon ordre

        const subtreeA = collectSubtree(a, edges);
        const subtreeB = collectSubtree(b, edges);
        if ([...subtreeA].some((id) => subtreeB.has(id))) continue;

        const delta = posB.x - posA.x;
        for (const id of subtreeA) {
          const p = positions.get(id);
          if (p) positions.set(id, { x: p.x + delta, y: p.y });
        }
        for (const id of subtreeB) {
          const p = positions.get(id);
          if (p) positions.set(id, { x: p.x - delta, y: p.y });
        }
      }
    }
  }
}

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

  const positions = new Map<string, Pos>();
  for (const n of nodes) {
    const placed = g.node(n.id);
    if (placed) positions.set(n.id, { x: placed.x, y: placed.y });
  }

  alignPortOrder(nodes, edges, positions);

  return nodes.map((n) => {
    const pos = positions.get(n.id);
    if (!pos) return n;
    const w = n.measured?.width ?? DEFAULT_WIDTH;
    const h = n.measured?.height ?? DEFAULT_HEIGHT;
    // dagre/positions donnent le centre du nœud ; React Flow attend le coin haut-gauche.
    return { ...n, position: { x: pos.x - w / 2, y: pos.y - h / 2 } };
  });
}
