import type { Edge, Node } from "@xyflow/react";
import type { ProgramFile, ProgramNode } from "./program";
import { PROGRAM_FORMAT_VERSION } from "./program";
import { BLOCK_BY_TYPE } from "./blocks";

/**
 * Traducteur entre le modèle React Flow (nodes/edges, utile pour le
 * rendu/l'interaction) et le format de programme canonique (docs/05
 * §5.1-§5.3). Le programme JSON reste la seule source de vérité
 * sauvegardée/échangée -- ces fonctions ne font que projeter dans les deux
 * sens (docs/06-moteur-de-blocs.md §6.1).
 */

export type BlockNodeData = {
  blockType: string;
  params: Record<string, string | number | boolean>;
};

export type BlockNode = Node<BlockNodeData, "block">;

export function programToFlow(program: ProgramFile): { nodes: BlockNode[]; edges: Edge[] } {
  const nodes: BlockNode[] = program.nodes.map((n) => ({
    id: String(n.id),
    type: "block",
    position: n.position,
    data: { blockType: n.type, params: n.params },
  }));

  const edges: Edge[] = program.connections.map((c, i) => ({
    id: `e${i}-${c.from.node}-${c.from.port}-${c.to.node}-${c.to.port}`,
    source: String(c.from.node),
    sourceHandle: c.from.port,
    target: String(c.to.node),
    targetHandle: c.to.port,
  }));

  return { nodes, edges };
}

export function flowToProgram(
  name: string,
  nodes: BlockNode[],
  edges: Edge[],
): ProgramFile {
  const programNodes: ProgramNode[] = nodes.map((n) => ({
    id: Number(n.id),
    type: n.data.blockType,
    params: n.data.params,
    position: n.position,
  }));

  const connections = edges.map((e) => ({
    from: { node: Number(e.source), port: e.sourceHandle ?? "out" },
    to: { node: Number(e.target), port: e.targetHandle ?? "in" },
  }));

  return {
    version: PROGRAM_FORMAT_VERSION,
    name,
    metadata: { created: new Date().toISOString() },
    nodes: programNodes,
    connections,
  };
}

/** Nombre d'arêtes entrantes sur un port donné, tous ports confondus pour
 * ce nœud -- >1 signifie un point de jonction explicite (docs/08 §8.3). */
export function incomingCount(edges: Edge[], nodeId: string): number {
  return edges.filter((e) => e.target === nodeId).length;
}

export function nextNodeId(nodes: BlockNode[]): number {
  return nodes.reduce((max, n) => Math.max(max, Number(n.id)), 0) + 1;
}

export function defaultParamsFor(blockType: string) {
  return { ...(BLOCK_BY_TYPE[blockType]?.defaultParams ?? {}) };
}
