// Tests de l'insertion de blocs (model/insertion.ts). Lancés avec `npm test`
// (node --test, Node 24 lit les .ts directement).
import { test } from "node:test";
import assert from "node:assert/strict";
import {
  findInsertPoint,
  insertBlockAt,
  NODE_FALLBACK_HEIGHT,
  NODE_FALLBACK_WIDTH,
  SHIFT,
  type EdgeLike,
  type NodeLike,
} from "../src/model/insertion.ts";

const node = (id: string, x: number, y: number): NodeLike => ({ id, position: { x, y } });
const edge = (source: string, target: string, sourceHandle = "out", targetHandle = "in"): EdgeLike => ({
  id: `${source}-${sourceHandle}-${target}-${targetHandle}`,
  source,
  target,
  sourceHandle,
  targetHandle,
});
const centerX = (n: NodeLike) => n.position.x + NODE_FALLBACK_WIDTH / 2;

// Départ (1) -> Caméra (2) -> deux vannes (3, 4) ; vannes -> Flash (5)
const nodes = [node("1", 200, 40), node("2", 200, 180), node("3", 60, 330), node("4", 340, 330), node("5", 200, 480)];
const edges = [edge("1", "2"), edge("2", "3"), edge("2", "4"), edge("3", "5"), edge("4", "5")];
const byId = (ns: NodeLike[], id: string) => ns.find((n) => n.id === id) as NodeLike;

test("pointer la sortie d'un bloc : point d'insertion 'out'", () => {
  const sx = centerX(byId(nodes, "2"));
  const sy = byId(nodes, "2").position.y + NODE_FALLBACK_HEIGHT;
  const ip = findInsertPoint({ x: sx, y: sy + 5 }, nodes, edges);
  assert.deepEqual(ip, { kind: "out", nodeId: "2" });
});

test("pointer l'entrée d'un bloc : point d'insertion 'in'", () => {
  const ip = findInsertPoint({ x: centerX(byId(nodes, "5")), y: byId(nodes, "5").position.y - 4 }, nodes, edges);
  assert.deepEqual(ip, { kind: "in", nodeId: "5" });
});

test("loin de tout point, un fil proche est visé", () => {
  // Milieu du fil 2 -> 3 : loin des poignées (2 sort à x=285, 3 entre à x=145).
  const mid = { x: 215, y: 295 };
  const ip = findInsertPoint(mid, nodes, edges);
  assert.equal(ip?.kind, "edge");
});

test("sortie d'un bloc à plusieurs sorties : tout le fan-out passe par le nouveau bloc", () => {
  const ns = [...nodes, node("9", 200, 0)];
  const res = insertBlockAt({ kind: "out", nodeId: "2" }, ns, edges, "9", "out");
  assert.ok(res);
  const pairs = res.edges.map((e) => `${e.source}>${e.target}`).sort();
  assert.deepEqual(pairs, ["2>9", "3>5", "4>5", "1>2", "9>3", "9>4"].sort());
  // Le nouveau bloc est placé sous la sortie, et le fan-out est après lui.
  assert.equal(byId(res.nodes, "9").position.y, byId(nodes, "2").position.y + NODE_FALLBACK_HEIGHT + 30);
});

test("sortie d'un bloc divergent sans entrée (Départ) : rebranchement complet", () => {
  const ns = [node("1", 200, 40), node("3", 60, 200), node("4", 340, 200), node("9", 0, 0)];
  const es = [edge("1", "3"), edge("1", "4")];
  const res = insertBlockAt({ kind: "out", nodeId: "1" }, [...ns], es, "9", "out");
  assert.ok(res);
  const pairs = res.edges.map((e) => `${e.source}>${e.target}`).sort();
  assert.deepEqual(pairs, ["1>9", "9>3", "9>4"].sort());
});

test("entrée d'un bloc convergent : toutes les entrées passent par le nouveau bloc", () => {
  const ns = [...nodes, node("9", 200, 400)];
  const res = insertBlockAt({ kind: "in", nodeId: "5" }, ns, edges, "9", "out");
  assert.ok(res);
  const pairs = res.edges.map((e) => `${e.source}>${e.target}`).sort();
  assert.deepEqual(pairs, ["1>2", "2>3", "2>4", "3>9", "4>9", "9>5"].sort());
});

test("fil coupé : le bloc se place au milieu et le reste du graphe est décalé", () => {
  const e = edge("1", "2");
  const ns = [...nodes, node("9", 0, 0)];
  const res = insertBlockAt({ kind: "edge", edge: e }, ns, edges, "9", "out");
  assert.ok(res);
  const pairs = res.edges.map((x) => `${x.source}>${x.target}`).sort();
  assert.deepEqual(pairs, ["1>9", "2>3", "2>4", "3>5", "4>5", "9>2"].sort());
  // Le bloc de destination (2) et son aval sont décalés pour faire la place.
  assert.equal(byId(res.nodes, "2").position.y, byId(nodes, "2").position.y + SHIFT);
  assert.equal(byId(res.nodes, "5").position.y, byId(nodes, "5").position.y + SHIFT);
  // Le bloc amont (1) n'est pas déplacé.
  assert.equal(byId(res.nodes, "1").position.y, 40);
});

test("sortie nommée (true/false) : insertion refusée, résultat ambigu", () => {
  const ns = [node("1", 0, 0), node("2", 0, 150), node("3", 200, 150)];
  const es = [edge("1", "2", "true"), edge("1", "3", "false")];
  assert.equal(insertBlockAt({ kind: "out", nodeId: "1" }, ns, es, "9", "out"), null);
});

test("sortie sans fil : insertion refusée", () => {
  const ns = [node("1", 0, 0), node("9", 0, 0)];
  assert.equal(insertBlockAt({ kind: "out", nodeId: "1" }, ns, [], "9", "out"), null);
});
