import { test } from "node:test";
import assert from "node:assert/strict";
import { expectedInputType, sensorMismatch } from "../src/model/sensorMatch.ts";

test("capteur détecté -> type éditeur attendu (table validée 2026-11-18)", () => {
  assert.equal(expectedInputType("contact"), "contact");
  assert.equal(expectedInputType("laser"), "photogate");
  assert.equal(expectedInputType("lumiere"), "photogate");
  assert.equal(expectedInputType("piezo"), "piezo");
});

test("capteurs sans type éditeur ou absent : aucun avertissement", () => {
  assert.equal(expectedInputType("absent"), null);
  assert.equal(expectedInputType("pir"), null);
  assert.equal(expectedInputType("hall"), null);
  assert.equal(expectedInputType("constructor"), null);
  assert.equal(sensorMismatch("photogate", "absent"), null);
  assert.equal(sensorMismatch("photogate", "pir"), null);
});

test("type du bloc identique au capteur détecté : pas d'avertissement", () => {
  assert.equal(sensorMismatch("contact", "contact"), null);
  assert.equal(sensorMismatch("photogate", "laser"), null);
  assert.equal(sensorMismatch("photogate", "lumiere"), null);
});

test("type différent du capteur détecté : avertissement avec les deux types", () => {
  assert.deepEqual(sensorMismatch("photogate", "contact"), { detected: "contact", expected: "photogate" });
  assert.deepEqual(sensorMismatch("contact", "piezo"), { detected: "piezo", expected: "contact" });
  assert.deepEqual(sensorMismatch("trigger", "laser"), { detected: "photogate", expected: "trigger" });
});
