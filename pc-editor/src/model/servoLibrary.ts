import { useCallback, useEffect, useState } from "react";
import { loadJSON, saveJSON } from "../storage.ts";

/**
 * Bibliothèque des types de servo (2026-11-18) : pour chaque type, la plage
 * d'impulsion acceptée et l'angle total. Préférence locale à ce navigateur ;
 * le programme embarque la liste (champ `servos`) pour qu'un autre poste la
 * retrouve. Le firmware ne lit jamais cette liste : il reçoit seulement le
 * rapport cyclique, déjà borné ici. Aucune latence ajoutée à l'exécution.
 *
 * Commande à 50 Hz : une période de 20 000 µs, donc 1 % = 200 µs.
 */
export interface ServoType {
  id: string;
  name: string;
  pulseMinUs: number;
  pulseMaxUs: number;
  angleDeg: number;
}

export const SERVO_FREQ_HZ = 50;
const PERIOD_US = 1_000_000 / SERVO_FREQ_HZ;

export const DEFAULT_SERVOS: ServoType[] = [
  { id: "sg90", name: "SG90", pulseMinUs: 1000, pulseMaxUs: 2000, angleDeg: 180 },
  { id: "td8120mg", name: "TD-8120MG (270°)", pulseMinUs: 500, pulseMaxUs: 2500, angleDeg: 270 },
];

/** Bornes entières du rapport cyclique (le firmware n'accepte que des pourcents entiers).
 * Arrondies vers l'intérieur : jamais une valeur hors de la plage du servo. */
export function servoDutyBounds(servo: ServoType): { min: number; max: number } {
  return {
    min: Math.ceil((servo.pulseMinUs / PERIOD_US) * 100),
    max: Math.floor((servo.pulseMaxUs / PERIOD_US) * 100),
  };
}

/** Angle approximatif d'un rapport cyclique, en degrés (plage linéaire 0 → angleDeg). */
export function servoAngleAt(servo: ServoType, dutyPct: number): number {
  const pulse = (dutyPct / 100) * PERIOD_US;
  const raw = ((pulse - servo.pulseMinUs) / (servo.pulseMaxUs - servo.pulseMinUs)) * servo.angleDeg;
  return Math.round(raw * 10) / 10;
}

/** Ramène un rapport cyclique dans les bornes du servo. */
export function clampDutyToServo(servo: ServoType, dutyPct: number): number {
  const { min, max } = servoDutyBounds(servo);
  return Math.min(max, Math.max(min, Math.round(dutyPct)));
}

/** Un type est valide si ses valeurs sont cohérentes et positives. */
export function isValidServo(servo: Partial<ServoType>): boolean {
  return (
    typeof servo.name === "string" &&
    servo.name.trim() !== "" &&
    typeof servo.pulseMinUs === "number" &&
    typeof servo.pulseMaxUs === "number" &&
    typeof servo.angleDeg === "number" &&
    servo.pulseMinUs > 0 &&
    servo.pulseMaxUs > servo.pulseMinUs &&
    servo.pulseMaxUs < PERIOD_US &&
    servo.angleDeg > 0
  );
}

/** Ajoute à `current` les types de `incoming` dont l'identifiant n'existe pas encore.
 * Un type déjà présent n'est jamais écrasé. */
export function mergeServos(current: ServoType[], incoming: ServoType[]): ServoType[] {
  const ids = new Set(current.map((s) => s.id));
  const added = incoming.filter((s) => isValidServo(s) && !ids.has(s.id));
  return [...current, ...added];
}

/** Lit une liste de types dans un fichier .tfprog ; ignore les entrées invalides. */
export function parseServos(value: unknown): ServoType[] {
  if (!Array.isArray(value)) return [];
  return value.filter((s): s is ServoType => {
    if (!s || typeof s !== "object") return false;
    const cand = s as Partial<ServoType>;
    return typeof cand.id === "string" && cand.id !== "" && isValidServo(cand);
  });
}

const STORAGE_KEY = "servoLibrary";

export function loadServoLibrary(): ServoType[] {
  const v = parseServos(loadJSON<unknown>(STORAGE_KEY));
  return v.length > 0 ? v : DEFAULT_SERVOS;
}

/** Bibliothèque persistée (ce navigateur) : ajout, modification et suppression d'un type. */
export function useServoLibrary() {
  const [servos, setServos] = useState<ServoType[]>(() => loadServoLibrary());

  useEffect(() => {
    saveJSON(STORAGE_KEY, servos);
  }, [servos]);

  const upsertServo = useCallback((servo: ServoType) => {
    setServos((prev) => (prev.some((s) => s.id === servo.id) ? prev.map((s) => (s.id === servo.id ? servo : s)) : [...prev, servo]));
  }, []);

  const removeServo = useCallback((id: string) => {
    setServos((prev) => prev.filter((s) => s.id !== id));
  }, []);

  const mergeIncoming = useCallback((incoming: ServoType[]) => {
    setServos((prev) => mergeServos(prev, incoming));
  }, []);

  return { servos, upsertServo, removeServo, mergeIncoming };
}
