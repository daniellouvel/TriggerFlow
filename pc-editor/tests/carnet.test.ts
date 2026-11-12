import { test } from "node:test";
import assert from "node:assert/strict";
import { sessionFromEvents, carnetMarkdown } from "../src/model/carnet.ts";
import type { LogEvent } from "../src/components/LogPanel.tsx";

test("carnet : seule la dernière séquence est gardée, avec sa date et son programme", () => {
  const events: LogEvent[] = [
    { tick: 0, kind: "start" },
    { tick: 10, kind: "output", channel: "Ancien", value: 1 },
    { tick: 100, kind: "start" },
    { tick: 150, kind: "pulse", channel: "Vanne 1", value: 100000 },
  ];
  const s = sessionFromEvents(events, "Essai", new Date("2026-11-12T10:00:00Z"));
  assert.ok(s);
  assert.equal(s.program, "Essai");
  assert.equal(s.events.length, 2);
  assert.equal(s.events[0].kind, "start");
  assert.equal(s.note, "");
});

test("carnet : rien à garder sans événement", () => {
  assert.equal(sessionFromEvents([], "Vide"), null);
});

test("carnet : export Markdown avec la note et sans les exécutions de bloc", () => {
  const md = carnetMarkdown([{
    id: "1", date: "2026-11-12T10:00:00.000Z", program: "Essai", note: "Vanne lente",
    events: [{ tick: 1, kind: "node_exec", node_index: 2 }, { tick: 150, kind: "pulse", channel: "Vanne 1", value: 100000 }],
  }]);
  assert.ok(md.includes("## 2026-11-12T10:00:00.000Z — Essai"));
  assert.ok(md.includes("Vanne lente"));
  assert.ok(md.includes("| 150 | pulse | Vanne 1 | 100000 |"));
  assert.ok(!md.includes("node_exec"));
});
