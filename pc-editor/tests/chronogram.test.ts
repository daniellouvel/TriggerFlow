// Chronogramme de la dernière séquence (model/chronogram.ts). `npm test`.
import { test } from "node:test";
import assert from "node:assert/strict";
import { buildChronogram, type DelayInfo } from "../src/model/chronogram.ts";
import type { LogEvent } from "../src/components/LogPanel.tsx";

test("une ligne par canal, instants relatifs au dernier démarrage", () => {
  const events: LogEvent[] = [
    { tick: 500, kind: "start" },
    { tick: 900, kind: "output", channel: "Vanne 1", value: 1 },
    { tick: 1500, kind: "pulse", channel: "Flash 1", value: 1000 },
    { tick: 2000, kind: "output", channel: "Vanne 1", value: 0 },
  ];
  const chrono = buildChronogram(events);
  assert.deepEqual(chrono.rows.map((r) => r.channel), ["Vanne 1", "Flash 1"]);
  assert.deepEqual(chrono.rows[0].marks, [{ kind: "high", start: 400, end: 1500 }]);
  assert.deepEqual(chrono.rows[1].marks, [{ kind: "pulse", start: 1000, width: 1000 }]);
  assert.equal(chrono.span, 2000);
});

test("sortie maintenue à 1 : bande jusqu'à la fin de la séquence si pas d'arrêt", () => {
  const events: LogEvent[] = [
    { tick: 0, kind: "start" },
    { tick: 100, kind: "output", channel: "Déclencheur", value: 1 },
    { tick: 3100, kind: "pulse", channel: "Flash 1", value: 50 },
  ];
  const chrono = buildChronogram(events);
  const trigger = chrono.rows.find((r) => r.channel === "Déclencheur")!;
  assert.deepEqual(trigger.marks, [{ kind: "high", start: 100, end: 3150 }]);
});

test("seule la dernière séquence est tracée", () => {
  const events: LogEvent[] = [
    { tick: 0, kind: "start" },
    { tick: 100, kind: "pulse", channel: "Flash 1", value: 50 },
    { tick: 9000, kind: "start" },
    { tick: 9300, kind: "pulse", channel: "Flash 2", value: 50 },
  ];
  const chrono = buildChronogram(events);
  assert.deepEqual(chrono.rows.map((r) => r.channel), ["Flash 2"]);
  assert.deepEqual(chrono.rows[0].marks, [{ kind: "pulse", start: 300, width: 50 }]);
});

test("entrées tracées, événements sans canal ignorés", () => {
  const events: LogEvent[] = [
    { tick: 10, kind: "start" },
    { tick: 20, kind: "input", channel: "Entrée 1", value: 1 },
    { tick: 25, kind: "node_exec", node_index: 3 },
    { tick: 30, kind: "measure", node_index: 2, value: 4000 },
    { tick: 40, kind: "delay_calc", node_index: 4, value: 900 },
  ];
  const chrono = buildChronogram(events);
  assert.deepEqual(chrono.rows, [{ channel: "Entrée 1", marks: [{ kind: "input", at: 10 }] }]);
});

test("un DELAY apparaît sur sa ligne, de son node_exec sur sa durée", () => {
  const events: LogEvent[] = [
    { tick: 0, kind: "start" },
    { tick: 100, kind: "node_exec", node_index: 2 },
    { tick: 100, kind: "output", channel: "Déclencheur", value: 1 },
    { tick: 600, kind: "node_exec", node_index: 5 }, // bloc sans délai : ignoré
  ];
  const delays = new Map<number, DelayInfo>([[2, { label: "Délai #3", durationUs: 500 }]]);
  const { rows, span } = buildChronogram(events, delays);
  const delay = rows.find((r) => r.channel === "Délai #3");
  assert.ok(delay, "ligne du délai présente");
  assert.deepEqual(delay.marks, [{ kind: "delay", start: 100, end: 600 }]);
  assert.equal(rows.some((r) => r.channel === "Déclencheur"), true);
  assert.equal(span, 600);
});

test("couleur de bloc : la ligne d'un canal prend la couleur choisie pour ce canal", () => {
  const events: LogEvent[] = [
    { tick: 0, kind: "start" },
    { tick: 10, kind: "pulse", channel: "Déclencheur", value: 5 },
    { tick: 20, kind: "pulse", channel: "Vanne 1", value: 5 },
  ];
  const colors = new Map([["Déclencheur", "#3e63dd"]]);
  const { rows } = buildChronogram(events, new Map(), colors);
  assert.equal(rows.find((r) => r.channel === "Déclencheur")?.color, "#3e63dd");
  assert.equal(rows.find((r) => r.channel === "Vanne 1")?.color, undefined);
});

test("sans marqueur de démarrage, tout le journal est pris ; vide donne une échelle de 1 µs", () => {
  const chrono = buildChronogram([{ tick: 5, kind: "output", channel: "Relais", value: 1 }]);
  assert.deepEqual(chrono.rows[0].marks, [{ kind: "high", start: 5, end: 5 }]);
  assert.deepEqual(buildChronogram([]), { rows: [], span: 1 });
});

test("une commande de prise apparaît sur la ligne de sa prise, à son instant", () => {
  const events = [
    { tick: 0, kind: "start" },
    { tick: 100, kind: "plug", node_index: 5, value: 0 },
    { tick: 1100, kind: "plug", node_index: 7, value: 1 }, // bloc inconnu : ignoré
    { tick: 5000, kind: "plug", node_index: 5, value: 1 },
  ] as unknown as LogEvent[];
  const plugs = new Map([[5, { label: "Lumière studio", color: "#ff0000" }]]);
  const { rows, span } = buildChronogram(events, new Map(), new Map(), plugs);
  assert.equal(rows.length, 1);
  assert.equal(rows[0].channel, "Lumière studio");
  assert.equal(rows[0].color, "#ff0000");
  assert.deepEqual(rows[0].marks, [
    { kind: "plug", at: 100, on: false },
    { kind: "plug", at: 5000, on: true },
  ]);
  assert.equal(span, 5000);
});
