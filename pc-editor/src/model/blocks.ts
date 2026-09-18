import type { ParamValue } from "./program";

/**
 * Catalogue de blocs (docs/06-moteur-de-blocs.md §6.4 / §6.3). Ajouter un
 * bloc = ajouter une entrée ici ; le canevas et le compilateur ne
 * connaissent jamais un type de bloc par un switch en dur.
 */

export type Category = "control" | "time" | "input" | "output" | "special";

export const CATEGORY_ORDER: Category[] = [
  "control",
  "time",
  "input",
  "output",
  "special",
];

export const CATEGORY_LABEL_KEY: Record<Category, string> = {
  control: "category.control",
  time: "category.time",
  input: "category.input",
  output: "category.output",
  special: "category.special",
};

/** Jetons de couleur -- déclarés ici, résolus en variables CSS par le composant.
 * Voir docs/mockups/block-editor-preview.html pour l'origine de cette palette. */
export const CATEGORY_COLOR_VAR: Record<Category, string> = {
  control: "--cat-control",
  time: "--cat-time",
  input: "--cat-input",
  output: "--cat-output",
  special: "--cat-special",
};

export type FieldKind = "duration" | "channel" | "select" | "radio" | "number" | "text";

export interface ParamField {
  key: string;
  labelKey: string;
  kind: FieldKind;
  options?: { value: string; labelKey: string }[];
  /** Visibilité conditionnelle (ajouté 2026-09-17 pour VARIABLE -- premier
   * champ à en avoir besoin) : si présent, le champ n'est rendu que quand
   * ça renvoie true pour les params actuels du nœud. */
  showIf?: (params: Record<string, ParamValue>) => boolean;
}

export interface BlockDescriptor {
  typeName: string; // identifiant machine stable, ex. "DELAY" (docs/05 §5.1)
  category: Category;
  labelKey: string;
  ins: number; // 0 pour START ; sinon 1 en général
  outs: number; // ports de sortie nommés si outPorts est défini
  outPorts?: string[]; // ex. ["true","false"] pour IF/COMPARE
  joinCapable?: boolean; // peut recevoir >1 connexion entrante (docs/08 §8.3)
  /** Câblage de valeur (2026-09-17, VARIABLE + vrais blocs logiques) --
   * miroir exact de BlockDescriptor.value_ins/produces_value côté
   * firmware (block.h). valueIns : absent/0 = aucune entrée valeur,
   * 1 = exactement une ("value0"), -1 = dynamique ("value0","value1",...
   * jusqu'à 4). valueOut : expose un port de sortie "value" unique. */
  valueIns?: 1 | -1;
  valueOut?: boolean;
  /** MERGE uniquement (2026-09-18) -- miroir de join_race côté firmware
   * (block.h) : ce bloc à jonction ne fonctionne pas en barrière (qui
   * attend toutes les branches) mais en course -- la première branche
   * arrivée continue immédiatement, les suivantes sont silencieusement
   * absorbées. N'affecte que l'infobulle du badge ⋈ (BlockNode.tsx) ;
   * le comptage d'entrées et la validation du compilateur restent
   * identiques à n'importe quel autre bloc joinCapable. */
  joinRace?: boolean;
  defaultParams: Record<string, ParamValue>;
  fields: ParamField[];
}

const duration = (key: string, labelKey: string): ParamField => ({
  key,
  labelKey,
  kind: "duration",
});
const channel = (key = "channel", labelKey = "field.channel"): ParamField => ({
  key,
  labelKey,
  kind: "channel",
});

const stateField = (): ParamField => ({
  key: "state",
  labelKey: "field.state",
  kind: "select",
  options: [
    { value: "on", labelKey: "field.state.on" },
    { value: "off", labelKey: "field.state.off" },
  ],
});

/** État forcé au STOP/RESET (docs 2026-09-16, docs/04-protocole-communication.md
 * §4.4) -- uniquement pour les sorties qui maintiennent un niveau (pas les
 * impulsions, qui reviennent seules au repos). Défaut "off" (dé-énergisé),
 * convention de sécurité électrique de docs/03 §3.4. */
const safeStateField = (): ParamField => ({
  key: "safeState",
  labelKey: "field.safe_state",
  kind: "select",
  options: [
    { value: "off", labelKey: "field.safe_state.off" },
    { value: "on", labelKey: "field.safe_state.on" },
  ],
});

/** Jetons canoniques (docs 2026-09-16) : miroir exact de
 * firmware/protocol/src/tf_program_compiler.c's operator mapping. */
const COMPARE_OPERATORS = [
  { value: "eq", labelKey: "field.operator.eq" },
  { value: "ne", labelKey: "field.operator.ne" },
  { value: "lt", labelKey: "field.operator.lt" },
  { value: "gt", labelKey: "field.operator.gt" },
  { value: "le", labelKey: "field.operator.le" },
  { value: "ge", labelKey: "field.operator.ge" },
];

/** Miroir exact de tf_program_compiler.c's formula mapping (LOGIC,
 * 2026-09-18 -- fusion des anciens blocs séparés Et/Ou en un seul bloc
 * avec ce sélecteur, demandé explicitement plutôt que deviné). */
const LOGIC_FORMULAS = [
  { value: "and", labelKey: "field.formula.and" },
  { value: "or", labelKey: "field.formula.or" },
];

/** join_capable côté firmware (block_registry.c) est true pour tout bloc
 * ins==1 -- décidé le 2026-09-17 : la jonction (barrière générique,
 * docs/08 §8.3) n'a aucune raison d'être limitée à quelques types, elle
 * marche pareil pour n'importe quel bloc. Ce catalogue doit rester le
 * miroir exact de ce registre (voir firmware/engine/include/block.h). */
export const BLOCKS: BlockDescriptor[] = [
  // ---- Contrôle ----
  { typeName: "START", category: "control", labelKey: "block.START", ins: 0, outs: 1, defaultParams: {}, fields: [] },
  { typeName: "STOP", category: "control", labelKey: "block.STOP", ins: 1, outs: 0, joinCapable: true, defaultParams: {}, fields: [] },
  { typeName: "END", category: "control", labelKey: "block.END", ins: 1, outs: 0, joinCapable: true, defaultParams: {}, fields: [] },
  { typeName: "LOOP", category: "control", labelKey: "block.LOOP", ins: 1, outs: 2, outPorts: ["continue", "done"], joinCapable: true, defaultParams: { count: 3 }, fields: [{ key: "count", labelKey: "field.count", kind: "number" }] },
  { typeName: "COUNTER", category: "control", labelKey: "block.COUNTER", ins: 1, outs: 2, outPorts: ["continue", "done"], joinCapable: true, defaultParams: { count: 3 }, fields: [{ key: "count", labelKey: "field.count", kind: "number" }] },
  { typeName: "VARIABLE", category: "control", labelKey: "block.VARIABLE", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { mode: "constant", channel: "Entrée 1", value: 0 }, fields: [
    { key: "mode", labelKey: "field.mode", kind: "radio", options: [
      { value: "constant", labelKey: "field.mode.constant" },
      { value: "capture_digital", labelKey: "field.mode.capture_digital" },
      { value: "capture_analog", labelKey: "field.mode.capture_analog" },
    ] },
    { ...channel(), showIf: (p) => p.mode === "capture_digital" || p.mode === "capture_analog" },
    { key: "value", labelKey: "field.value", kind: "number", showIf: (p) => p.mode === "constant" },
  ] },
  { typeName: "IF", category: "control", labelKey: "block.IF", ins: 1, outs: 2, outPorts: ["true", "false"], joinCapable: true, valueIns: 1, valueOut: true, defaultParams: {}, fields: [] },
  { typeName: "COMPARE", category: "control", labelKey: "block.COMPARE", ins: 1, outs: 2, outPorts: ["true", "false"], joinCapable: true, valueIns: 1, valueOut: true, defaultParams: { operator: "gt", threshold: 500 }, fields: [{ key: "operator", labelKey: "field.operator", kind: "select", options: COMPARE_OPERATORS }, { key: "threshold", labelKey: "field.threshold", kind: "number" }] },
  { typeName: "LOGIC", category: "control", labelKey: "block.LOGIC", ins: 1, outs: 2, outPorts: ["true", "false"], joinCapable: true, valueIns: -1, valueOut: true, defaultParams: { formula: "and" }, fields: [{ key: "formula", labelKey: "field.formula", kind: "select", options: LOGIC_FORMULAS }] },
  { typeName: "NOT", category: "control", labelKey: "block.NOT", ins: 1, outs: 2, outPorts: ["true", "false"], joinCapable: true, valueIns: 1, valueOut: true, defaultParams: {}, fields: [] },
  { typeName: "MERGE", category: "control", labelKey: "block.MERGE", ins: 1, outs: 1, joinCapable: true, joinRace: true, defaultParams: {}, fields: [] },

  // ---- Temporel ----
  { typeName: "DELAY", category: "time", labelKey: "block.DELAY", ins: 1, outs: 1, joinCapable: true, defaultParams: { duration: 20, unit: "ms" }, fields: [duration("duration", "field.duration")] },
  { typeName: "PULSE", category: "time", labelKey: "block.PULSE", ins: 1, outs: 1, joinCapable: true, defaultParams: { duration: 100, unit: "us" }, fields: [duration("duration", "field.duration")] },
  { typeName: "TIMEOUT", category: "time", labelKey: "block.TIMEOUT", ins: 1, outs: 1, joinCapable: true, defaultParams: { duration: 1, unit: "s" }, fields: [duration("duration", "field.duration")] },

  // ---- Entrée ----
  { typeName: "DIGITAL_INPUT", category: "input", labelKey: "block.DIGITAL_INPUT", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Entrée 1" }, fields: [channel()] },
  { typeName: "INPUT_EDGE", category: "input", labelKey: "block.INPUT_EDGE", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Entrée 1", edge: "rising" }, fields: [channel(), { key: "edge", labelKey: "field.edge", kind: "select", options: [{ value: "rising", labelKey: "field.edge.rising" }, { value: "falling", labelKey: "field.edge.falling" }] }] },
  { typeName: "PHOTOGATE", category: "input", labelKey: "block.PHOTOGATE", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Photogate 1", edge: "rising" }, fields: [channel(), { key: "edge", labelKey: "field.edge", kind: "select", options: [{ value: "rising", labelKey: "field.edge.rising" }, { value: "falling", labelKey: "field.edge.falling" }] }] },
  { typeName: "PIEZO", category: "input", labelKey: "block.PIEZO", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Piezo 1" }, fields: [channel()] },
  { typeName: "TRIGGER", category: "input", labelKey: "block.TRIGGER", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Trigger 1" }, fields: [channel()] },
  { typeName: "SENSOR", category: "input", labelKey: "block.SENSOR", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Entrée 2" }, fields: [channel()] },

  // ---- Sortie ----
  { typeName: "DIGITAL_OUTPUT", category: "output", labelKey: "block.DIGITAL_OUTPUT", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Sortie 1", state: "on", safeState: "off" }, fields: [channel(), stateField(), safeStateField()] },
  { typeName: "PULSE_OUTPUT", category: "output", labelKey: "block.PULSE_OUTPUT", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Sortie 1", duration: 100, unit: "us" }, fields: [channel(), duration("duration", "field.duration")] },
  { typeName: "PWM", category: "output", labelKey: "block.PWM", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Sortie 1", state: "on", duty: 50, freq: 1000, safeState: "off" }, fields: [channel(), stateField(), { key: "duty", labelKey: "field.duty", kind: "number" }, { key: "freq", labelKey: "field.freq", kind: "number" }, safeStateField()] },

  // ---- Spécialisé ----
  { typeName: "VALVE", category: "special", labelKey: "block.VALVE", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Vanne 1", state: "on", safeState: "off" }, fields: [channel(), stateField(), safeStateField()] },
  { typeName: "FLASH_TRIGGER", category: "special", labelKey: "block.FLASH_TRIGGER", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Flash 1", duration: 100, unit: "us" }, fields: [channel(), duration("duration", "field.duration")] },
  { typeName: "CAMERA_TRIGGER", category: "special", labelKey: "block.CAMERA_TRIGGER", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Caméra 1", duration: 5, unit: "ms" }, fields: [channel(), duration("duration", "field.duration")] },
  { typeName: "LASER", category: "special", labelKey: "block.LASER", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Sortie 2", state: "on", safeState: "off" }, fields: [channel(), stateField(), safeStateField()] },
  { typeName: "SOLENOID", category: "special", labelKey: "block.SOLENOID", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Vanne 2", state: "on", safeState: "off" }, fields: [channel(), stateField(), safeStateField()] },
  { typeName: "STROBE", category: "special", labelKey: "block.STROBE", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Flash 2", duration: 50, unit: "us" }, fields: [channel(), duration("duration", "field.duration")] },
];

export const BLOCK_BY_TYPE: Record<string, BlockDescriptor> = Object.fromEntries(
  BLOCKS.map((b) => [b.typeName, b]),
);

export function blocksByCategory(cat: Category): BlockDescriptor[] {
  return BLOCKS.filter((b) => b.category === cat);
}
