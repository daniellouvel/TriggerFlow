import { test } from "node:test";
import assert from "node:assert/strict";
import {
  DEFAULT_SERVOS,
  clampDutyToServo,
  isValidServo,
  mergeServos,
  parseServos,
  servoAngleAt,
  servoDutyBounds,
  type ServoType,
} from "../src/model/servoLibrary.ts";

const SG90 = DEFAULT_SERVOS.find((s) => s.id === "sg90") as ServoType;
const TD = DEFAULT_SERVOS.find((s) => s.id === "td8120mg") as ServoType;

test("bornes entières à 50 Hz : jamais hors de la plage du servo", () => {
  // TD-8120MG : 0,5 à 2,5 ms = 2,5 à 12,5 % ; bornes entières vers l'intérieur : 3 à 12.
  assert.deepEqual(servoDutyBounds(TD), { min: 3, max: 12 });
  // SG90 : 1 à 2 ms = 5 à 10 %, déjà entiers.
  assert.deepEqual(servoDutyBounds(SG90), { min: 5, max: 10 });
});

test("angle approximatif d'un rapport cyclique", () => {
  // 3 % = 0,6 ms : (600 - 500) / 2000 * 270 = 13,5°
  assert.equal(servoAngleAt(TD, 3), 13.5);
  // 12 % = 2,4 ms : (2400 - 500) / 2000 * 270 = 256,5°
  assert.equal(servoAngleAt(TD, 12), 256.5);
  // SG90, 7,5 % n'est pas entier, mais 7 % = 1,4 ms : 0,4 / 1,0 * 180 = 72°
  assert.equal(servoAngleAt(SG90, 7), 72);
});

test("clamp : une valeur hors plage est ramenée aux bornes", () => {
  assert.equal(clampDutyToServo(TD, 1), 3);
  assert.equal(clampDutyToServo(TD, 2), 3);
  assert.equal(clampDutyToServo(TD, 13), 12);
  assert.equal(clampDutyToServo(TD, 50), 12);
  assert.equal(clampDutyToServo(TD, 7), 7);
  assert.equal(clampDutyToServo(SG90, 2), 5);
});

test("validation : valeurs cohérentes seulement", () => {
  assert.equal(isValidServo(TD), true);
  assert.equal(isValidServo({ ...TD, name: "  " }), false);
  assert.equal(isValidServo({ ...TD, pulseMinUs: 2500, pulseMaxUs: 500 }), false);
  assert.equal(isValidServo({ ...TD, pulseMaxUs: 20000 }), false);
  assert.equal(isValidServo({ ...TD, angleDeg: 0 }), false);
  assert.equal(isValidServo({ ...TD, pulseMinUs: 0 }), false);
});

test("fusion : un type existant n'est jamais écrasé par un import", () => {
  const imported: ServoType = { ...SG90, name: "Modifié ailleurs", angleDeg: 90 };
  const custom: ServoType = { id: "mon-servo", name: "Mon servo", pulseMinUs: 800, pulseMaxUs: 2200, angleDeg: 200 };
  const merged = mergeServos(DEFAULT_SERVOS, [imported, custom]);
  assert.equal(merged.length, DEFAULT_SERVOS.length + 1);
  assert.equal(merged.find((s) => s.id === "sg90")?.name, "SG90");
  assert.ok(merged.some((s) => s.id === "mon-servo"));
});

test("lecture d'un fichier : entrées invalides ignorées", () => {
  const parsed = parseServos([TD, { id: "", name: "x", pulseMinUs: 1, pulseMaxUs: 2, angleDeg: 1 }, "bruit", null]);
  assert.deepEqual(parsed, [TD]);
  assert.deepEqual(parseServos(undefined), []);
  assert.deepEqual(parseServos({ pas: "une liste" }), []);
});
