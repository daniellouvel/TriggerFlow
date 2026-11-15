import { loadJSON, saveJSON } from "../storage.ts";

/**
 * Bibliothèque des flashs étalonnés et table des flashs d'un programme
 * (2026-11-02).
 *
 * Un flash ne s'allume pas à l'instant où on le déclenche, et ce retard
 * dépend de sa puissance : à faible puissance l'éclair est court et son
 * front arrive plus tôt. Chaque flash a donc un étalonnage par puissance,
 * mesuré par le boîtier (FLASH_TEST : impulsion, puis front du capteur de
 * lumière). La bibliothèque vit dans ce navigateur (localStorage), avec
 * export/import en fichier ; un programme garde dans `flashes` une copie
 * du retard de chaque sortie, pour rester juste ouvert ailleurs.
 */

export interface FlashCalibration {
  power: string; // "1/16", ou saisie libre
  latencyUs: number; // moyenne
  minUs: number;
  maxUs: number;
  shots: number;
  date: string; // ISO
  /** Retard saisi à la main, sans série d'éclairs (2026-11-06). Absent pour
   * un étalonnage mesuré. */
  manual?: boolean;
}

export interface FlashProfile {
  id: string;
  name: string;
  calibrations: FlashCalibration[];
  /** Temps d'impulsion par défaut, en ms (2026-11-15). Absent = le bloc garde sa durée.
   * Appliqué à la durée du bloc quand on choisit ce flash. */
  pulseMs?: number;
}

/** Une sortie flash du programme : quel flash, à quelle puissance, et le
 * retard retenu au moment du choix (copie, voir plus haut). */
export interface FlashAssignment {
  profileId: string;
  name: string;
  power: string;
  latencyUs: number;
  estimated: boolean;
}

export type FlashTable = Record<string, FlashAssignment>;

export const FLASH_OUTPUTS = ["Flash 1", "Flash 2", "Flash 3", "Flash 4"];
export const STANDARD_POWERS = ["1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128"];

const STORAGE_KEY = "flashLibrary";

export function loadLibrary(): FlashProfile[] {
  const lib = loadJSON<FlashProfile[]>(STORAGE_KEY);
  return Array.isArray(lib) ? lib.filter((p) => p && typeof p.id === "string" && Array.isArray(p.calibrations)) : [];
}

export function saveLibrary(lib: FlashProfile[]): void {
  saveJSON(STORAGE_KEY, lib);
}

/** "1/16" -> 0.0625, "0.5" -> 0.5 ; null si illisible. */
export function powerFraction(power: string): number | null {
  const text = power.trim().replace(",", ".");
  const m = /^(\d+(?:\.\d+)?)\s*\/\s*(\d+(?:\.\d+)?)$/.exec(text);
  const value = m ? Number(m[1]) / Number(m[2]) : Number(text);
  return Number.isFinite(value) && value > 0 && value <= 1 ? value : null;
}

/** Retard d'un flash à une puissance : la mesure si cette puissance est
 * étalonnée, sinon une estimation entre les deux puissances étalonnées
 * les plus proches (interpolation linéaire en stops, log2 de la
 * puissance), ou la plus proche si on sort de la plage. null sans aucun
 * étalonnage. */
export function latencyFor(profile: FlashProfile, power: string): { latencyUs: number; estimated: boolean } | null {
  const exact = profile.calibrations.find((c) => c.power === power);
  if (exact) return { latencyUs: exact.latencyUs, estimated: false };
  const target = powerFraction(power);
  const points = profile.calibrations
    .map((c) => ({ stops: Math.log2(powerFraction(c.power) ?? NaN), us: c.latencyUs }))
    .filter((p) => Number.isFinite(p.stops))
    .sort((a, b) => a.stops - b.stops);
  if (target === null || points.length === 0) return null;
  const x = Math.log2(target);
  if (x <= points[0].stops) return { latencyUs: points[0].us, estimated: true };
  const last = points[points.length - 1];
  if (x >= last.stops) return { latencyUs: last.us, estimated: true };
  for (let i = 1; i < points.length; i++) {
    const a = points[i - 1];
    const b = points[i];
    if (x <= b.stops) {
      const k = (x - a.stops) / (b.stops - a.stops);
      return { latencyUs: Math.round(a.us + k * (b.us - a.us)), estimated: true };
    }
  }
  return { latencyUs: last.us, estimated: true };
}

/** Ajoute ou remplace l'étalonnage d'une puissance (un ré-étalonnage
 * remplace l'ancien). Crée le flash si `profileId` n'existe pas. */
export function withCalibration(
  lib: FlashProfile[],
  profileId: string | null,
  name: string,
  calib: FlashCalibration,
): { lib: FlashProfile[]; profileId: string } {
  const existing = profileId ? lib.find((p) => p.id === profileId) : undefined;
  const id = existing?.id ?? `flash-${Date.now().toString(36)}`;
  const base: FlashProfile = existing ?? { id, name, calibrations: [] };
  const updated: FlashProfile = {
    ...base,
    name: name || base.name,
    calibrations: [...base.calibrations.filter((c) => c.power !== calib.power), calib].sort(
      (a, b) => (powerFraction(b.power) ?? 0) - (powerFraction(a.power) ?? 0),
    ),
  };
  return { lib: existing ? lib.map((p) => (p.id === id ? updated : p)) : [...lib, updated], profileId: id };
}

/** Moyenne, mini et maxi d'une série d'éclairs. */
export function summarizeShots(shots: number[]): { latencyUs: number; minUs: number; maxUs: number } {
  const sum = shots.reduce((a, b) => a + b, 0);
  return {
    latencyUs: Math.round(sum / shots.length),
    minUs: Math.min(...shots),
    maxUs: Math.max(...shots),
  };
}

export function isFlashTable(value: unknown): value is FlashTable {
  return !!value && typeof value === "object" && !Array.isArray(value);
}

/** Valeur « sans configuration » d'un bloc Déclencheur flash : aucun flash de
 * la bibliothèque, donc aucun retard connu (2026-11-06). */
export const NO_FLASH = "none";

/** Affectation d'une sortie à partir d'un flash de la bibliothèque et d'une
 * puissance (2026-11-06). null si le flash est inconnu, ou si la puissance
 * n'est pas lisible ou n'a pas d'étalonnage utilisable. */
export function assignmentFor(lib: FlashProfile[], profileId: string, power: string): FlashAssignment | null {
  const prof = lib.find((p) => p.id === profileId);
  if (!prof) return null;
  const lat = latencyFor(prof, power);
  if (!lat) return null;
  return { profileId: prof.id, name: prof.name, power, latencyUs: lat.latencyUs, estimated: lat.estimated };
}

/** Paramètres d'un Déclencheur flash repris de la table du programme pour une
 * sortie (2026-11-06). Sans entrée pour cette sortie : « sans configuration ». */
export function flashParamsFor(output: string, table: FlashTable): { flashProfile: string; flashPower: string } {
  const entry = table[output];
  if (!entry) return { flashProfile: NO_FLASH, flashPower: "1/16" };
  return { flashProfile: entry.profileId, flashPower: entry.power };
}

/** Canal par défaut d'un nouveau Déclencheur flash : la première sortie qui a
 * déjà une entrée dans la table du programme, sinon Flash 1. */
export function defaultFlashOutput(table: FlashTable): string {
  return FLASH_OUTPUTS.find((o) => table[o]) ?? FLASH_OUTPUTS[0];
}
