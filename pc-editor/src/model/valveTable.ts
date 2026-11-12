import { channelOptionsFor } from "./channelPools.ts";
import type { ValveProfile } from "./valveLibrary";

/**
 * Table des électrovannes du programme (2026-11-06) : pour chaque sortie
 * « Vanne N », le modèle de la bibliothèque qui y est branché. Enregistrée avec
 * le programme (champ `valves`), comme la table des flashs. Le firmware l'ignore.
 */
export interface ValveAssignment {
  profileId: string;
  name: string;
  openMs: number;
}

export type ValveTable = Record<string, ValveAssignment>;

export const VALVE_OUTPUTS: string[] = channelOptionsFor("VALVE") ?? [];

export function isValveTable(value: unknown): value is ValveTable {
  return !!value && typeof value === "object" && !Array.isArray(value);
}

/** Branche un modèle sur une sortie (profile = null : la sortie n'a plus de modèle).
 * Une vanne n'est branchée qu'à une sortie : son ancienne sortie est libérée.
 * Ne modifie pas `table`. */
export function assignValve(table: ValveTable, output: string, profile: ValveProfile | null): ValveTable {
  const next: ValveTable = {};
  for (const [out, entry] of Object.entries(table)) {
    if (out === output) continue;
    if (profile && entry.profileId === profile.id) continue;
    next[out] = entry;
  }
  if (profile) next[output] = { profileId: profile.id, name: profile.name, openMs: profile.openMs };
  return next;
}

/** Libère toutes les sorties qu'occupe un modèle (modèle sans sortie, ou supprimé). */
export function releaseValve(table: ValveTable, profileId: string): ValveTable {
  const next: ValveTable = {};
  for (const [out, entry] of Object.entries(table)) {
    if (entry.profileId !== profileId) next[out] = entry;
  }
  return next;
}

/** Recale la table sur la bibliothèque : une sortie dont le modèle a disparu perd son entrée ;
 * les noms et temps d'un modèle modifié sont repris. */
export function syncValveTable(table: ValveTable, library: ValveProfile[]): ValveTable {
  const next: ValveTable = {};
  for (const [out, entry] of Object.entries(table)) {
    const prof = library.find((p) => p.id === entry.profileId);
    if (prof) next[out] = { profileId: prof.id, name: prof.name, openMs: prof.openMs };
  }
  return next;
}

/** Canal par défaut d'un nouveau bloc Vanne : la première sortie déjà configurée, sinon Vanne 1. */
export function defaultValveOutput(table: ValveTable): string {
  return VALVE_OUTPUTS.find((o) => table[o]) ?? VALVE_OUTPUTS[0] ?? "Vanne 1";
}
