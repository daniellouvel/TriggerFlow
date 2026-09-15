import type { Edge } from "@xyflow/react";
import type { BlockNode } from "./graphAdapter";

/**
 * Validation de graphe à l'édition (docs/05-format-programme.md §5.4,
 * docs/06-moteur-de-blocs.md §6.1) : tout nœud non atteignable depuis START
 * est un programme mal formé, signalé avant même l'export.
 */
export interface ValidationResult {
  unreachable: Set<string>;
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
  return { unreachable };
}
