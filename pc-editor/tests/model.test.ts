// Tests du modèle : validation du graphe, aller-retour programme <-> canevas,
// programme envoyé au contrôleur, traduction des refus. `npm test`.
import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { validateGraph, durationMicros, MAX_WAIT_US } from "../src/model/validate.ts";
import { flowToProgram, programToFlow, type BlockNode } from "../src/model/graphAdapter.ts";
import { buildProgram } from "../src/model/buildProgram.ts";
import { deviceErrorKey, deviceFaultKey, KNOWN_DEVICE_ERRORS } from "../src/protocol/deviceErrors.ts";
import { fr } from "../src/i18n/fr.ts";

type EdgeLike = { id: string; source: string; target: string; sourceHandle?: string; targetHandle?: string };

const node = (id: string, blockType: string, params: Record<string, string | number | boolean> = {}): BlockNode => ({
  id,
  type: "block",
  position: { x: 0, y: Number(id) * 100 },
  data: { blockType, params },
});
const edge = (source: string, target: string, sourceHandle = "out", targetHandle = "in"): EdgeLike => ({
  id: `${source}-${sourceHandle}-${target}-${targetHandle}`,
  source,
  target,
  sourceHandle,
  targetHandle,
});

test("validation : bloc non relié à Départ signalé inaccessible", () => {
  const nodes = [node("1", "START"), node("2", "END"), node("3", "DELAY", { duration: 5, unit: "ms" })];
  const result = validateGraph(nodes, [edge("1", "2")]);
  assert.deepEqual([...result.unreachable], ["3"]);
  assert.equal(result.illegalCycle.size, 0);
});

test("validation : un cycle sans Boucle est refusé, avec Boucle il est permis", () => {
  const plain = [node("1", "START"), node("2", "DELAY", { duration: 1, unit: "ms" }), node("3", "DELAY", { duration: 1, unit: "ms" })];
  const bad = validateGraph(plain, [edge("1", "2"), edge("2", "3"), edge("3", "2")]);
  assert.deepEqual([...bad.illegalCycle].sort(), ["2", "3"]);

  const looped = [node("1", "START"), node("2", "LOOP", { count: 3 }), node("3", "DELAY", { duration: 1, unit: "ms" }), node("4", "END")];
  const good = validateGraph(looped, [edge("1", "2"), edge("2", "3", "continue"), edge("3", "2"), edge("2", "4", "done")]);
  assert.equal(good.illegalCycle.size, 0);
  assert.equal(good.unreachable.size, 0);
});

test("validation : source de valeur jamais exécutée signalée sur le consommateur", () => {
  const nodes = [node("1", "START"), node("2", "VARIABLE", { mode: "constant", value: 1 }), node("3", "NOT")];
  const result = validateGraph(nodes, [edge("2", "3")]);
  assert.ok(result.valueSourceUnreachable.has("3"));
});

test("durée : conversion en microsecondes et limites du firmware", () => {
  assert.equal(durationMicros({ duration: 20, unit: "ms" }), 20_000);
  assert.equal(durationMicros({ duration: 1.5, unit: "s" }), 1_500_000);
  assert.equal(durationMicros({ duration: 100, unit: "us" }), 100);
  assert.equal(durationMicros({}), null);
  assert.equal(MAX_WAIT_US, 30 * 60 * 1_000_000);

  const nodes = [
    node("1", "START"),
    node("2", "DELAY", { duration: -5, unit: "ms" }),
    node("3", "DELAY", { duration: 2400, unit: "s" }),
    node("4", "DELAY", { duration: 1800, unit: "s" }),
    // Champ durée caché (état "on") : sa valeur n'est pas jugée.
    node("5", "VALVE", { channel: "Vanne 1", state: "on", duration: -1, unit: "ms" }),
    node("6", "VALVE", { channel: "Vanne 1", state: "pulse", duration: -1, unit: "ms" }),
  ];
  const result = validateGraph(nodes, []);
  assert.deepEqual([...result.durationOutOfRange].sort(), ["2", "3", "6"]);
});

test("validation : mode tir avec une prise connectée signalé", () => {
  const plug = node("2", "SMART_PLUG", { address: "192.168.1.50", action: "on" });
  const withShoot = validateGraph([node("1", "START", { shoot_mode: "on" }), plug, node("3", "END")], [edge("1", "2"), edge("2", "3")]);
  assert.deepEqual([...withShoot.shootModePlug], ["2"]);
  const without = validateGraph([node("1", "START", { shoot_mode: "off" }), plug, node("3", "END")], [edge("1", "2"), edge("2", "3")]);
  assert.equal(without.shootModePlug.size, 0);
  // Durée maximale : entier de 0 à 1440 minutes.
  assert.equal(validateGraph([node("1", "START", { shoot_mode: "on", shoot_max_min: 5 })], []).shootMaxInvalid.size, 0);
  assert.equal(validateGraph([node("1", "START", { shoot_mode: "on", shoot_max_min: 0 })], []).shootMaxInvalid.size, 0);
  assert.equal(validateGraph([node("1", "START", { shoot_mode: "on", shoot_max_min: 2.5 })], []).shootMaxInvalid.size, 1);
  assert.equal(validateGraph([node("1", "START", { shoot_mode: "on", shoot_max_min: 1441 })], []).shootMaxInvalid.size, 1);
  // Ancien programme : Départ sans le paramètre, mode tir désactivé.
  const old = validateGraph([node("1", "START"), plug, node("3", "END")], [edge("1", "2"), edge("2", "3")]);
  assert.equal(old.shootModePlug.size, 0);
});

test("aller-retour canevas -> programme -> canevas", () => {
  const nodes = [node("1", "START"), node("2", "LOGIC", { formula: "a+b" }), node("7", "END")];
  const edges = [edge("1", "2", "out", "a"), edge("2", "7", "true")];
  const program = flowToProgram("essai", nodes, edges as never);
  assert.equal(program.version, 1);
  assert.deepEqual(program.nodes.map((n) => [n.id, n.type]), [[1, "START"], [2, "LOGIC"], [7, "END"]]);
  assert.deepEqual(program.connections, [
    { from: { node: 1, port: "out" }, to: { node: 2, port: "a" } },
    { from: { node: 2, port: "true" }, to: { node: 7, port: "in" } },
  ]);

  const back = programToFlow(program);
  assert.deepEqual(back.nodes.map((n) => [n.id, n.data.blockType, n.position]), nodes.map((n) => [n.id, n.data.blockType, n.position]));
  assert.deepEqual(
    back.edges.map((e) => [e.source, e.sourceHandle, e.target, e.targetHandle]),
    edges.map((e) => [e.source, e.sourceHandle, e.target, e.targetHandle]),
  );
});

test("import : les anciens fils « value » sont écartés, un programme sans position est rangé", () => {
  const program = {
    version: 1,
    name: "ancien",
    nodes: [
      { id: 1, type: "START", params: {} },
      { id: 2, type: "VARIABLE", params: { mode: "constant", value: 1 } },
      { id: 3, type: "NOT", params: {} },
    ],
    connections: [
      { from: { node: 1, port: "out" }, to: { node: 2, port: "in" } },
      { from: { node: 2, port: "out" }, to: { node: 3, port: "in" } },
      { from: { node: 2, port: "value" }, to: { node: 3, port: "value0" } },
    ],
  };
  const flow = programToFlow(program as never);
  assert.equal(flow.edges.length, 2);
  for (const n of flow.nodes) {
    assert.ok(Number.isFinite(n.position.x) && Number.isFinite(n.position.y));
  }
  assert.notDeepEqual(flow.nodes[0].position, flow.nodes[2].position);
});

test("programme envoyé : retard compensé du Délai calculé, en microsecondes", () => {
  const calc = (flash: string) => [node("1", "START"), node("2", "DELAY_CALC", { distance: 200, motion: "fall", flash, correction: 0 })];
  const flashes = { "Flash 1": { profileId: "f", name: "SB", power: "1/16", latencyUs: 85, estimated: false } };
  const valves = { "Vanne 2": { profileId: "v", name: "Vanne", openMs: 12.5 } };

  const latency = (flash: string) => buildProgram("p", calc(flash), [], flashes, valves).nodes[1].params.flash_latency;
  assert.equal(latency("Flash 1"), 85); // déjà en µs
  assert.equal(latency("Vanne 2"), 12_500); // 12,5 ms tenus en ms dans la table
  assert.equal(latency("none"), 0);
  assert.equal(latency("Flash 3"), 0); // sortie sans flash étalonné

  const program = buildProgram("p", calc("none"), [], flashes, valves);
  assert.deepEqual(program.flashes, flashes);
  assert.deepEqual(program.valves, valves);
  assert.equal(buildProgram("p", calc("none"), [], {}, {}).flashes, undefined);
});

test("refus du contrôleur : chaque message connu a une traduction", () => {
  for (const message of KNOWN_DEVICE_ERRORS) {
    const key = deviceErrorKey(message);
    assert.ok(key && fr[key], `pas de traduction pour « ${message} »`);
  }
  assert.equal(deviceErrorKey("un message jamais vu"), null);
  assert.equal(deviceErrorKey(undefined), null);
  assert.equal(deviceFaultKey("branches"), "fw.fault.branches");
  assert.ok(fr["fw.fault.branches"]);
  assert.equal(deviceFaultKey(undefined), null);
});

test("refus du contrôleur : aucun message du firmware n'est oublié", () => {
  // Chaque refus écrit en dur dans le firmware doit avoir sa traduction :
  // un message ajouté côté C sans passer par deviceErrors.ts fait échouer ce test.
  const root = new URL("../../firmware/protocol/src/", import.meta.url);
  const compiler = readFileSync(new URL("tf_program_compiler.c", root), "utf8");
  const commands = readFileSync(new URL("tf_commands.c", root), "utf8");

  const messages = new Set<string>();
  for (const m of compiler.matchAll(/error_result\(\s*TF_COMPILE_\w+,\s*[^,]+,\s*"((?:[^"\\]|\\.)*)"\)/g)) {
    messages.add(m[1].replaceAll('\\"', '"'));
  }
  for (const m of commands.matchAll(/\\"error\\":\\"((?:[^"\\]|\\[^"])*?)\\"/g)) {
    messages.add(m[1]);
  }
  assert.ok(messages.size > 30, `seulement ${messages.size} messages trouvés : l'extraction ne marche plus`);

  // Réponses des outils de réglage des entrées et de la mise à jour : hors du
  // périmètre de cette table (leurs panneaux affichent déjà leur propre texte).
  const outOfScope = [/input/, /gain/, /sensor/, /edge counter/, /flash/, /update/, /chunk/, /size\/crc32/, /offset\/data/,
    /program uses every channel/, /missing output/, /unknown output/, /missing channel\/state/, /^%s$/];
  const missing = [...messages].filter((m) => !KNOWN_DEVICE_ERRORS.includes(m) && !outOfScope.some((re) => re.test(m)));
  assert.deepEqual(missing, []);
});
