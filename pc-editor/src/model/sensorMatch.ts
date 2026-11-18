/**
 * Correspondance entre le capteur détecté par la carte V3 (résistance
 * d'identification, lue par GET_SENSORS) et le type d'un bloc Entrée de
 * l'éditeur (2026-11-18). Table proposée puis validée par l'utilisateur :
 *
 *   contact (0 Ω)        -> contact
 *   laser (220 Ω), lumière (910 Ω) -> photogate
 *   piezo (2,2 kΩ)       -> piezo
 *
 * Les autres capteurs (audio, PIR, module, émetteur IR, hall, codes libres)
 * et « trigger » n'ont pas de type correspondant : aucun avertissement pour eux.
 * Absent : pas d'avertissement (entrée peut-être volontairement libre).
 */
const DETECTED_TO_TYPE: Record<string, string> = {
  contact: "contact",
  laser: "photogate",
  lumiere: "photogate",
  piezo: "piezo",
};

/** Type éditeur attendu pour un capteur détecté, ou null si aucun. */
export function expectedInputType(detected: string): string | null {
  return Object.prototype.hasOwnProperty.call(DETECTED_TO_TYPE, detected) ? DETECTED_TO_TYPE[detected] : null;
}

/** Capteur détecté différent du type du bloc : renvoie les deux types
 * (détecté, réglé), sinon null. */
export function sensorMismatch(blockType: unknown, detected: string): { detected: string; expected: string } | null {
  const expected = expectedInputType(detected);
  if (expected === null || blockType === expected) return null;
  return { detected: expected, expected: String(blockType ?? "") };
}
