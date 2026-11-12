import type { Edge, Node } from "@xyflow/react";
import type { ProgramFile, ProgramNode, ProgramNodeUi } from "./program";
import { PROGRAM_FORMAT_VERSION, type ParamValue } from "./program.ts";
import { withBlockDefaults, type BlockDefaults } from "./blockDefaults.ts";
import { BLOCK_BY_TYPE } from "./blocks.ts";
import { autoLayout } from "./autoLayout.ts";
import { defaultFlashOutput, flashParamsFor, type FlashTable } from "./flashLibrary.ts";
import { defaultValveOutput, type ValveTable } from "./valveTable.ts";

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
  /** Nom et couleur de repérage (présentation seulement). */
  ui?: ProgramNodeUi;
};

export type BlockNode = Node<BlockNodeData, "block">;

export function programToFlow(program: ProgramFile): { nodes: BlockNode[]; edges: Edge[] } {
  /* Fils unifiés (2026-09-18) : un ancien fichier .tfprog.json exporté
   * avant ce changement peut encore contenir des connexions "value"/
   * "valueN" séparées -- désormais sans point d'ancrage réel dans
   * BlockNode.tsx (plus de port "value"). Ignorées silencieusement à
   * l'import : la connexion "in" équivalente (déjà présente dans tout
   * fichier de cette session, le geste câblait toujours les deux) porte
   * déjà la même information sous le nouveau modèle. */
  const connections = program.connections.filter(
    (c) => c.from.port !== "value" && !/^value\d+$/.test(c.to.port),
  );
  const edges: Edge[] = connections.map((c, i) => ({
    id: `e${i}-${c.from.node}-${c.from.port}-${c.to.node}-${c.to.port}`,
    source: String(c.from.node),
    sourceHandle: c.from.port,
    target: String(c.to.node),
    targetHandle: c.to.port,
  }));

  /* Un programme renvoyé par la carte (DOWNLOAD_PROGRAM) n'a pas de positions :
   * le firmware ne les stocke pas. Sans position, React Flow plante au premier
   * rendu (page blanche, 2026-11-06). On place alors tout le graphe par auto-
   * disposition, comme le bouton Ranger. */
  let nodes: BlockNode[] = program.nodes.map((n) => ({
    id: String(n.id),
    type: "block",
    position: n.position ?? { x: 0, y: 0 },
    data: { blockType: n.type, params: n.params, ui: n.ui },
  }));
  if (program.nodes.some((n) => !n.position)) {
    nodes = autoLayout(nodes, edges);
  }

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
    // Champ absent plutôt que vide : un fichier sans repérage reste identique à avant.
    ...(n.data.ui && (n.data.ui.label || n.data.ui.color) ? { ui: n.data.ui } : {}),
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

/** Miroir de TF_MAX_VALUE_INPUTS (firmware/engine/include/scheduler.h)
 * -- combien d'opérandes Logique peut atteindre en grandissant. Depuis
 * le 2026-09-18 (fils unifiés), ce plafond s'applique directement au
 * nombre d'arêtes entrantes ordinaires d'un bloc consommateur de valeur
 * -- il n'existe plus de port "value" séparé à compter. */
export const TF_MAX_VALUE_INPUTS = 4;

/** Nombre d'arêtes entrantes sur ce nœud -- >1 signifie un point de
 * jonction explicite (docs/08 §8.3). */
export function incomingCount(edges: Edge[], nodeId: string): number {
  return edges.filter((e) => e.target === nodeId).length;
}

export function nextNodeId(nodes: BlockNode[]): number {
  return nodes.reduce((max, n) => Math.max(max, Number(n.id)), 0) + 1;
}

export function defaultParamsFor(blockType: string, flashTable?: FlashTable, valveTable?: ValveTable, blockDefaults?: BlockDefaults) {
  /* Préférences de l'utilisateur (Paramètres) appliquées avant les tables du programme. */
  const base = withBlockDefaults(blockType, { ...(BLOCK_BY_TYPE[blockType]?.defaultParams ?? {}) }, blockDefaults) as Record<string, ParamValue>;
  /* Déclencheur flash (2026-11-06) : canal et réglage viennent de la table du programme. */
  if (blockType === "FLASH_TRIGGER" && flashTable) {
    const output = defaultFlashOutput(flashTable);
    return { ...base, channel: output, ...flashParamsFor(output, flashTable) };
  }
  /* Électrovanne (2026-11-06) : canal par défaut = première sortie configurée du programme. */
  if (blockType === "VALVE" && valveTable) {
    return { ...base, channel: defaultValveOutput(valveTable) };
  }
  return base;
}
