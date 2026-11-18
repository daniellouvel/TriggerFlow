/**
 * Types miroir du format de programme (docs/05-format-programme.md).
 * Le graphe édité par le GUI EST ce format -- pas de modèle divergent à
 * synchroniser (docs/06-moteur-de-blocs.md §6.1).
 */

import type { ValveTable } from "./valveTable";
import type { FlashTable } from "./flashLibrary";
import type { ServoType } from "./servoLibrary";

export const PROGRAM_FORMAT_VERSION = 1;

export type ParamValue = string | number | boolean;

export interface ProgramNode {
  id: number;
  type: string; // identifiant machine stable, ex. "DELAY" -- jamais traduit (docs/10 §10.2)
  params: Record<string, ParamValue>;
  /** Position d'édition sur le canevas -- pas dans le contrat d'exécution,
   * mais fait partie du fichier .tfprog pour rouvrir le graphe tel quel. */
  position: { x: number; y: number };
  /** Présentation seulement (nom affiché, couleur) -- jamais lu par le
   * firmware, qui ignore ce champ. Absent = bloc sans nom ni couleur. */
  ui?: ProgramNodeUi;
}

export interface ProgramNodeUi {
  label?: string;
  color?: string; // une des clés de model/blockColors.ts
}

export interface ProgramPort {
  node: number;
  port: string; // "in" | "out" | "true" | "false" | ...
}

export interface ProgramConnection {
  from: ProgramPort;
  to: ProgramPort;
}

export interface ProgramFile {
  version: number;
  name: string;
  metadata?: { created?: string; author?: string };
  nodes: ProgramNode[];
  connections: ProgramConnection[];
  /** Flashs du programme (2026-11-02) : quel flash étalonné, à quelle
   * puissance, sur chaque sortie flash, avec une copie de son retard --
   * voir model/flashLibrary.ts. Ignoré par le firmware. */
  flashes?: FlashTable;
  /** Électrovannes du programme (2026-11-06) : modèle par sortie, voir model/valveTable.ts. Ignoré par le firmware. */
  valves?: ValveTable;
  /** Prises connectées du programme (2026-11-13) : nom, adresse, et état au STOP
   * ("none", "on", "off"). Lu par la carte : c'est elle qui commande la prise au STOP. */
  plugs?: ProgramPlug[];
  /** Types de servo utilisés par le programme (2026-11-18) : voir model/servoLibrary.ts. Ignoré par le firmware. */
  servos?: ServoType[];
}

export interface ProgramPlug {
  name: string;
  address: string;
  stop?: "none" | "on" | "off";
}

export function createEmptyProgram(name: string): ProgramFile {
  return {
    version: PROGRAM_FORMAT_VERSION,
    name,
    metadata: { created: new Date().toISOString() },
    nodes: [],
    connections: [],
  };
}
