/**
 * Insertion d'un bloc sur le canevas (2026-11-06) : logique pure, sans React
 * Flow ni DOM, pour pouvoir la tester avec `node --test` (voir
 * tests/insertion.test.ts). App.tsx ne fait que la brancher sur l'état.
 *
 * Règles :
 * - pointer la SORTIE d'un bloc (point du bas) : le bloc se place juste
 *   dessous, et toutes les sorties de ce bloc passent par lui ;
 * - pointer l'ENTRÉE d'un bloc (point du haut) : le bloc se place juste
 *   dessus, et toutes les entrées passent par lui ;
 * - sinon, un fil proche est coupé en son milieu.
 * Les blocs situés en aval (ou en amont, pour une entrée) sont décalés pour
 * ne pas être recouverts par le bloc inséré.
 */
import { distanceToSegment } from "./geometry.ts";

export const NODE_FALLBACK_WIDTH = 170;
export const NODE_FALLBACK_HEIGHT = 80;
export const EDGE_INSERT_THRESHOLD = 30;
/** Rayon d'accroche autour d'une poignée d'entrée ou de sortie. */
export const HANDLE_SNAP = 40;
/** Espace vertical entre un bloc inséré et son voisin, et décalage appliqué. */
export const GAP = 30;
export const SHIFT = NODE_FALLBACK_HEIGHT + GAP + 10;

export interface NodeLike {
  id: string;
  position: { x: number; y: number };
  measured?: { width?: number; height?: number };
}

export interface EdgeLike {
  id: string;
  source: string;
  target: string;
  sourceHandle?: string | null;
  targetHandle?: string | null;
}

export type InsertPoint = { kind: "out" | "in"; nodeId: string } | { kind: "edge"; edge: EdgeLike };

export interface Point {
  x: number;
  y: number;
}

function sizeOf(n: NodeLike): { w: number; h: number } {
  return { w: n.measured?.width ?? NODE_FALLBACK_WIDTH, h: n.measured?.height ?? NODE_FALLBACK_HEIGHT };
}

/** Point d'insertion sous `point`, ou null si rien n'est visé. */
export function findInsertPoint<N extends NodeLike, E extends EdgeLike>(
  point: Point,
  nodes: N[],
  edges: E[],
): InsertPoint | null {
  let bestHandle: { d: number; p: InsertPoint } | null = null;
  for (const node of nodes) {
    const { w, h } = sizeOf(node);
    const cx = node.position.x + w / 2;
    if (edges.some((e) => e.source === node.id)) {
      const d = Math.hypot(point.x - cx, point.y - (node.position.y + h));
      if (d <= HANDLE_SNAP && (!bestHandle || d < bestHandle.d)) bestHandle = { d, p: { kind: "out", nodeId: node.id } };
    }
    if (edges.some((e) => e.target === node.id)) {
      const d = Math.hypot(point.x - cx, point.y - node.position.y);
      if (d <= HANDLE_SNAP && (!bestHandle || d < bestHandle.d)) bestHandle = { d, p: { kind: "in", nodeId: node.id } };
    }
  }
  if (bestHandle) return bestHandle.p;

  let best: E | null = null;
  let bestDist = EDGE_INSERT_THRESHOLD;
  for (const e of edges) {
    const source = nodes.find((n) => n.id === e.source);
    const target = nodes.find((n) => n.id === e.target);
    if (!source || !target) continue;
    const s = sizeOf(source);
    const t = sizeOf(target);
    const a = { x: source.position.x + s.w / 2, y: source.position.y + s.h };
    const b = { x: target.position.x + t.w / 2, y: target.position.y };
    const dist = distanceToSegment(point, a, b);
    if (dist < bestDist) {
      bestDist = dist;
      best = e;
    }
  }
  return best ? { kind: "edge", edge: best } : null;
}

function edgeId(source: string, sourceHandle: string | null, target: string, targetHandle: string | null): string {
  return `e-${source}-${sourceHandle ?? ""}-${target}-${targetHandle ?? ""}`;
}

function makeEdge(source: string, sourceHandle: string | null, target: string, targetHandle: string | null): EdgeLike {
  return { id: edgeId(source, sourceHandle, target, targetHandle), source, target, sourceHandle, targetHandle };
}

/** Nœuds atteignables depuis `starts` en suivant les fils `dir` (aval ou amont). */
function reachable<E extends EdgeLike>(starts: string[], edges: E[], dir: "down" | "up"): Set<string> {
  const seen = new Set<string>(starts);
  const stack = [...starts];
  while (stack.length > 0) {
    const cur = stack.pop() as string;
    for (const e of edges) {
      const from = dir === "down" ? e.source : e.target;
      const to = dir === "down" ? e.target : e.source;
      if (from === cur && !seen.has(to)) {
        seen.add(to);
        stack.push(to);
      }
    }
  }
  return seen;
}

/** Place `nodeId` au bon endroit et rebranche les fils. Renvoie les tableaux
 * mis à jour, ou null si l'insertion n'est pas possible (ports nommés,
 * absence de fil du bon côté). `nodes` doit déjà contenir le bloc inséré. */
export function insertBlockAt<N extends NodeLike, E extends EdgeLike>(
  ip: InsertPoint,
  nodes: N[],
  edges: E[],
  nodeId: string,
  insertOutPort: string,
): { nodes: N[]; edges: E[] } | null {
  if (ip.kind === "edge") {
    const e = ip.edge;
    const source = nodes.find((n) => n.id === e.source);
    const target = nodes.find((n) => n.id === e.target);
    if (!source || !target) return null;
    const s = sizeOf(source);
    const t = sizeOf(target);
    const cx = (source.position.x + s.w / 2 + target.position.x + t.w / 2) / 2;
    const cy = (source.position.y + s.h + target.position.y) / 2;
    const pos = { x: cx - NODE_FALLBACK_WIDTH / 2, y: cy - NODE_FALLBACK_HEIGHT / 2 };
    const down = reachable([e.target], edges, "down");
    const nextNodes = nodes.map((n) => {
      if (n.id === nodeId) return { ...n, position: pos };
      if (down.has(n.id)) return { ...n, position: { ...n.position, y: n.position.y + SHIFT } };
      return n;
    });
    const rest = edges.filter((x) => x.id !== e.id);
    const nextEdges = [
      ...rest,
      makeEdge(e.source, e.sourceHandle ?? null, nodeId, "in"),
      makeEdge(nodeId, insertOutPort, e.target, e.targetHandle ?? null),
    ] as E[];
    return { nodes: nextNodes as N[], edges: nextEdges };
  }

  const anchor = nodes.find((n) => n.id === ip.nodeId);
  if (!anchor) return null;
  const a = sizeOf(anchor);
  const x = anchor.position.x + a.w / 2 - NODE_FALLBACK_WIDTH / 2;

  if (ip.kind === "out") {
    const outs = edges.filter((e) => e.source === ip.nodeId);
    if (outs.length === 0 || outs.some((e) => (e.sourceHandle ?? "out") !== "out")) return null;
    const down = reachable(outs.map((o) => o.target), edges, "down");
    const nextNodes = nodes.map((n) => {
      if (n.id === nodeId) return { ...n, position: { x, y: anchor.position.y + a.h + GAP } };
      if (down.has(n.id)) return { ...n, position: { ...n.position, y: n.position.y + SHIFT } };
      return n;
    });
    const rest = edges.filter((e) => !outs.some((o) => o.id === e.id));
    const nextEdges = [
      ...rest,
      makeEdge(ip.nodeId, outs[0].sourceHandle ?? null, nodeId, "in"),
      ...outs.map((o) => makeEdge(nodeId, insertOutPort, o.target, o.targetHandle ?? null)),
    ] as E[];
    return { nodes: nextNodes as N[], edges: nextEdges };
  }

  // Entrée : le bloc se place au-dessus, et toutes les entrées passent par lui.
  const ins = edges.filter((e) => e.target === ip.nodeId);
  if (ins.length === 0) return null;
  const up = reachable(ins.map((i) => i.source), edges, "up");
  const nextNodes = nodes.map((n) => {
    if (n.id === nodeId) return { ...n, position: { x, y: anchor.position.y - NODE_FALLBACK_HEIGHT - GAP } };
    if (up.has(n.id)) return { ...n, position: { ...n.position, y: n.position.y - SHIFT } };
    return n;
  });
  const rest = edges.filter((e) => !ins.some((i) => i.id === e.id));
  const nextEdges = [
    ...rest,
    ...ins.map((i) => makeEdge(i.source, i.sourceHandle ?? null, nodeId, "in")),
    makeEdge(nodeId, insertOutPort, ip.nodeId, ins[0].targetHandle ?? null),
  ] as E[];
  return { nodes: nextNodes as N[], edges: nextEdges };
}
