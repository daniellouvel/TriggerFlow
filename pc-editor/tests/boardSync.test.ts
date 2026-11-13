// Comparaison écran / carte (model/boardSync.ts). `npm test`.
import { test } from "node:test";
import assert from "node:assert/strict";
import { programFingerprint } from "../src/model/boardSync.ts";

const base = {
  nodes: [
    { id: 1, type: "START", params: {}, position: { x: 0, y: 0 } },
    { id: 2, type: "VALVE", params: { channel: "Vanne 1", state: "on" }, position: { x: 0, y: 100 } },
  ],
  connections: [{ from: { node: 1, port: "out" }, to: { node: 2, port: "in" } }],
};

test("la disposition et les noms ne changent pas la comparaison", () => {
  const moved = {
    ...base,
    nodes: base.nodes.map((n) => ({ ...n, position: { x: 500, y: 9 }, ui: { label: "Nouveau nom", color: "red" } })),
  };
  assert.equal(programFingerprint(moved), programFingerprint(base));
});

test("un paramètre changé est détecté", () => {
  const changed = {
    ...base,
    nodes: [base.nodes[0], { ...base.nodes[1], params: { channel: "Vanne 1", state: "off" } }],
  };
  assert.notEqual(programFingerprint(changed), programFingerprint(base));
});

import { renamedPlugs } from "../src/model/plugLibrary.ts";

test("un renommage garde l'identifiant : l'ancien nom retrouve la prise renommée", () => {
  const prev = [{ id: "a", name: "Prise 1", address: "192.168.4.50" }];
  const next = [{ id: "a", name: "Lumiere", address: "192.168.4.50" }];
  const map = renamedPlugs(prev, next);
  assert.equal(map.get("Prise 1")?.name, "Lumiere");
  assert.equal(map.get("Nom inconnu"), undefined);
});
