import { loadJSON, saveJSON } from "../storage.ts";

/**
 * Liste des prises connectées de l'éditeur (2026-11-13).
 *
 * Chaque prise a un nom et une adresse sur le réseau de la carte. Les blocs
 * Prise connectée choisissent la prise par son nom ; l'adresse est recopiée
 * dans le bloc, donc le programme reste autonome et s'exécute sans l'éditeur
 * (même principe que la table des flashs, voir flashLibrary.ts). Vit dans ce
 * navigateur (localStorage).
 */

/** Types de prise connus. Chaque type a son pilote côté carte (firmware PLUG_CONFIG) :
 * seules les options qu'il sait régler sont proposées (2026-11-13). */
export const PLUG_TYPES = [{ value: "shelly_gen1", labelKey: "plug.type.shelly_gen1" }] as const;
export type PlugType = (typeof PLUG_TYPES)[number]["value"];
export type PlugDefaultState = "on" | "off" | "last";

export interface PlugEntry {
  id: string;
  name: string;
  address: string;
  /** Type de prise (pilote côté carte). Absent = Shelly Gen1. */
  type?: PlugType;
  /** Réglages de la prise, appliqués sur demande (« Appliquer à la prise »). */
  ledWifiOff?: boolean;
  ledPowerOff?: boolean;
  defaultState?: PlugDefaultState;
  /** État de la prise quand un STOP arrête la séquence (2026-11-13). "none" = inchangée. */
  stopState?: "none" | "on" | "off";
}

/** La table des prises telle qu'elle part dans le programme : seulement les prises
 * dont l'adresse est valide, sans les identifiants internes. */
export function plugsForProgram(list: PlugEntry[]): { name: string; address: string; stop: "none" | "on" | "off" }[] {
  return list
    .filter((p) => p.name.trim() !== "" && plugAddressOk(p.address))
    .slice(0, 4)
    .map((p) => ({ name: p.name.trim(), address: p.address, stop: p.stopState ?? "none" }));
}

/** Prises d'un programme ouvert : ajoute celles qui manquent dans la liste locale (par nom),
 * sans toucher aux prises déjà présentes. Le fichier du programme porte la liste (2026-11-13). */
export function mergePlugsFromProgram(current: PlugEntry[], programPlugs: { name: string; address: string; stop?: string }[]): PlugEntry[] {
  const known = new Set(current.map((p) => p.name));
  const added = programPlugs
    .filter((p) => typeof p.name === "string" && p.name !== "" && !known.has(p.name) && plugAddressOk(p.address))
    .map((p) => ({
      id: newPlugId(),
      name: p.name,
      address: p.address,
      stopState: (p.stop === "on" || p.stop === "off" ? p.stop : "none") as "none" | "on" | "off",
    }));
  return added.length === 0 ? current : [...current, ...added];
}

const STORAGE_KEY = "plugList";

export function loadPlugs(): PlugEntry[] {
  const list = loadJSON<PlugEntry[]>(STORAGE_KEY);
  return Array.isArray(list)
    ? list.filter((p) => p && typeof p.id === "string" && typeof p.name === "string" && typeof p.address === "string")
    : [];
}

/** Réglages d'une prise tels que la carte les attend (PLUG_CONFIG, settings). */
export function plugSettingsFor(p: PlugEntry): Record<string, boolean | string> {
  return {
    led_status_disable: p.ledWifiOff === true,
    led_power_disable: p.ledPowerOff === true,
    default_state: p.defaultState ?? "off",
  };
}

export function savePlugs(list: PlugEntry[]): void {
  saveJSON(STORAGE_KEY, list);
}

/** Même règle que le firmware (plug_address_ok, hal_esp32s3.c) : une IP ou un
 * nom local, sans caractère qui pourrait changer le chemin de la requête. */
export function plugAddressOk(address: string): boolean {
  return /^[A-Za-z0-9.-]+$/.test(address);
}

/** IPv4 pointée « a.b.c.d », quatre nombres de 0 à 255 (même règle que la carte,
 * pour l'adresse et le masque de son réseau). */
export function isIpv4(text: string): boolean {
  const parts = text.split(".");
  return parts.length === 4 && parts.every((p) => /^\d{1,3}$/.test(p) && Number(p) <= 255);
}

/** Pour chaque ancien nom de prise, la prise après modification (même identifiant).
 * Calculé au moment de la frappe, à partir de la liste d'avant : la mise à jour des
 * blocs n'a pas à relire une liste qui peut déjà avoir changé (2026-11-13). */
export function renamedPlugs(prev: PlugEntry[], next: PlugEntry[]): Map<string, PlugEntry> {
  const byOldName = new Map<string, PlugEntry>();
  for (const old of prev) {
    const after = next.find((p) => p.id === old.id);
    if (after) byOldName.set(old.name, after);
  }
  return byOldName;
}

/** Adresse de la prise nommée, ou null si elle n'est pas dans la liste. */
export function plugAddressFor(list: PlugEntry[], name: string): string | null {
  return list.find((p) => p.name === name)?.address ?? null;
}

export function newPlugId(): string {
  return `plug-${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 6)}`;
}
