import { test } from "node:test";
import assert from "node:assert/strict";
import { withBlockDefaults, configurableFields } from "../src/model/blockDefaults.ts";
import { defaultParamsFor } from "../src/model/graphAdapter.ts";

test("valeurs par défaut : seules les options connues du bloc sont appliquées", () => {
  const base = { channel: "Vanne 1", state: "pulse", pulseWait: "off" };
  const applied = withBlockDefaults("VALVE", base, { VALVE: { pulseWait: "on" } });
  assert.equal(applied.pulseWait, "on");
  assert.equal(applied.channel, "Vanne 1");
  // Valeur hors options, champ non réglable (channel) ou bloc absent : ignorés.
  assert.equal(withBlockDefaults("VALVE", base, { VALVE: { pulseWait: "peut-être" } }).pulseWait, "off");
  assert.equal(withBlockDefaults("VALVE", base, { VALVE: { channel: "Vanne 9" } }).channel, "Vanne 1");
  assert.equal(withBlockDefaults("DELAY", base, { VALVE: { pulseWait: "on" } }), base);
});

test("réglables : attente de fin d'impulsion et réglage en prise de vue seulement", () => {
  const keys = configurableFields("VALVE").map((f) => f.key).sort();
  assert.deepEqual(keys, ["live", "pulseWait"]);
  assert.deepEqual(configurableFields("START"), []);
});

test("nouveau bloc : la préférence s'applique à la pose, sans toucher aux tables du programme", () => {
  const params = defaultParamsFor("DELAY", undefined, undefined, { DELAY: { live: "on" } });
  assert.equal(params.live, "on");
  assert.equal(params.unit, "ms");
});
