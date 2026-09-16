import type { Edge } from "@xyflow/react";
import type { BlockNode } from "./graphAdapter";

/**
 * Validation de graphe à l'édition (docs/05-format-programme.md §5.4,
 * docs/06-moteur-de-blocs.md §6.1) :
 *  - tout nœud non atteignable depuis START est un programme mal formé ;
 *  - un cycle n'est légitime que s'il passe par un bloc LOOP ou COUNTER
 *    (boucle explicite) -- un cycle accidentel entre blocs de flux normal
 *    est signalé séparément.
 */
export interface ValidationResult {
  unreachable: Set<string>;
  illegalCycle: Set<string>;
}

const LOOP_BLOCK_TYPES = new Set(["LOOP", "COUNTER"]);

function findCycles(nodes: BlockNode[], edges: Edge[]): Set<string>[] {
  const adjacency = new Map<string, string[]>();
  for (const e of edges) {
    if (!adjacency.has(e.source)) adjacency.set(e.source, []);
    adjacency.get(e.source)!.push(e.target);
  }

  const cycles: Set<string>[] = [];
  const visited = new Set<string>();
  const stack: string[] = [];
  const onStack = new Set<string>();

  function dfs(nodeId: string) {
    visited.add(nodeId);
    stack.push(nodeId);
    onStack.add(nodeId);
    for (const next of adjacency.get(nodeId) ?? []) {
      if (onStack.has(next)) {
        const idx = stack.indexOf(next);
        cycles.push(new Set(stack.slice(idx)));
      } else if (!visited.has(next)) {
        dfs(next);
      }
    }
    stack.pop();
    onStack.delete(nodeId);
  }

  for (const n of nodes) {
    if (!visited.has(n.id)) dfs(n.id);
  }
  return cycles;
}

export function validateGraph(nodes: BlockNode[], edges: Edge[]): ValidationResult {
  const start = nodes.find((n) => n.data.blockType === "START");
  const reached = new Set<string>();
  if (start) {
    const queue = [start.id];
    reached.add(start.id);
    while (queue.length) {
      const current = queue.shift()!;
      for (const e of edges) {
        if (e.source === current && !reached.has(e.target)) {
          reached.add(e.target);
          queue.push(e.target);
        }
      }
    }
  }
  const unreachable = new Set(nodes.filter((n) => !reached.has(n.id)).map((n) => n.id));

  const illegalCycle = new Set<string>();
  for (const cycle of findCycles(nodes, edges)) {
    const hasLoopBlock = [...cycle].some((id) => {
      const n = nodes.find((nn) => nn.id === id);
      return n && LOOP_BLOCK_TYPES.has(n.data.blockType);
    });
    if (!hasLoopBlock) {
      cycle.forEach((id) => illegalCycle.add(id));
    }
  }

  return { unreachable, illegalCycle };
}
