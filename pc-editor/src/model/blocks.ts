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

/* "plug" (2026-11-13) : choix d'une prise de la liste de l'éditeur (plugLibrary.ts),
 * rendu par PropertiesPanel avec la liste courante. */
export type FieldKind = "duration" | "channel" | "select" | "radio" | "number" | "text" | "plug" | "servo";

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
  /** LOGIC uniquement (2026-09-21) -- miroir exact de
   * BlockDescriptor.value_port_names côté firmware (block.h) : ports
   * d'entrée NOMMÉS plutôt qu'un unique "in" générique, nécessaire dès
   * qu'une formule libre (ex. "a+b+c.d") n'est plus symétrique -- l'ordre
   * de câblage seul ne suffit plus à savoir quel fil est quelle lettre.
   * BlockNode.tsx rend un handle nommé par entrée listée ici au lieu du
   * handle "in" générique ; graphAdapter.ts n'a rien à changer, il utilise
   * déjà targetHandle tel quel. */
  valuePortNames?: string[];
  /** MERGE uniquement (2026-09-18) -- miroir de join_race côté firmware
   * (block.h) : ce bloc à jonction ne fonctionne pas en barrière (qui
   * attend toutes les branches) mais en course -- la première branche
   * arrivée continue immédiatement, les suivantes sont silencieusement
   * absorbées. N'affecte que l'infobulle du badge ⋈ (BlockNode.tsx) ;
   * le comptage d'entrées et la validation du compilateur restent
   * identiques à n'importe quel autre bloc joinCapable. */
  joinRace?: boolean;
  /** START uniquement (2026-09-22) -- le moteur n'a qu'un seul point
   * d'entrée réel : tf_program_compiler.c s'arrête au premier nœud de
   * type "START" qu'il rencontre et ignore silencieusement tout autre
   * bloc Départ (aucune erreur de compilation, la branche qui en part
   * n'est simplement jamais exécutée -- trouvé en pratique par
   * l'utilisateur, deux Départ séparés, la seconde branche entière
   * restait morte). Empêché ici au dépôt plutôt que laissé se compiler
   * silencieusement de travers -- voir Palette.tsx et App.tsx's onDrop. */
  singleton?: boolean;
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

/** `pulse` (2026-09-18) n'a de sens que pour les 4 sorties à niveau
 * maintenu (DIGITAL_OUTPUT/VALVE) qui appellent
 * `pulseFields()` ci-dessous en plus -- PWM garde ses 2 seules options,
 * un carburateur continu n'a pas de notion d'impulsion. */
const stateField = (withPulse = false): ParamField => ({
  key: "state",
  labelKey: "field.state",
  kind: "select",
  options: [
    { value: "on", labelKey: "field.state.on" },
    { value: "off", labelKey: "field.state.off" },
    ...(withPulse ? [{ value: "pulse", labelKey: "field.state.pulse" }] : []),
  ],
});

/** Champs additionnels pour le mode Impulsion (2026-09-18) des sorties à
 * niveau maintenu : réutilise le même exécuteur/mécanisme matériel que
 * Sortie impulsion/Déclencheur flash (`hal_pulse_output`), donc les
 * mêmes champs Durée -- juste conditionnés à `state === "pulse"`, et
 * "État au STOP" caché dans ce mode (une impulsion n'a pas d'état stable
 * à forcer, même règle que Sortie impulsion). */
const pulseFields = (): ParamField[] => [
  // Libellé dédié plutôt que `field.duration` générique : il porte le
  // plafond de 10 s, qui est réel côté firmware (`TF_ESP32S3_PULSE_MAX_TICKS`,
  // hal_esp32s3.c) -- au-delà, la largeur est tronquée. Plafond produit
  // assumé qui borne le tampon statique de symboles RMT, pas une limite
  // du matériel.
  { ...duration("duration", "field.duration.pulse"), showIf: (p) => p.state === "pulse" },
];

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

/* pulseWait (2026-11-06) : en mode Impulsion, le graphe attend la fin de
 * l'impulsion avant de continuer (firmware exec_digital_output). "off" par
 * défaut : comportement d'avant, la branche continue aussitôt. */
const liveField = (): ParamField => ({
  key: "live",
  labelKey: "field.live",
  kind: "select",
  options: [
    { value: "off", labelKey: "field.live.off" },
    { value: "on", labelKey: "field.live.on" },
  ],
});

const pulseWaitField = (): ParamField => ({
  key: "pulseWait",
  labelKey: "field.pulse_wait",
  kind: "select",
  options: [
    { value: "off", labelKey: "field.pulse_wait.off" },
    { value: "on", labelKey: "field.pulse_wait.on" },
  ],
  showIf: (p) => p.state === "pulse",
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

/** join_capable côté firmware (block_registry.c) est true pour tout bloc
 * ins==1 -- décidé le 2026-09-17 : la jonction (barrière générique,
 * docs/08 §8.3) n'a aucune raison d'être limitée à quelques types, elle
 * marche pareil pour n'importe quel bloc. Ce catalogue doit rester le
 * miroir exact de ce registre (voir firmware/engine/include/block.h).
 *
 * Retirés le 2026-09-18 comme doublons purs (même exécuteur, même pool de
 * canaux, mêmes champs -- seule l'étiquette changeait) : Impulsion
 * (temporel) et Délai d'expiration, tous deux identiques à Délai ;
 * Compteur, identique à Boucle ; et le *bloc* Stop, identique à Fin.
 * Ce dernier était le plus nuisible : son nom laissait croire qu'il
 * forçait les états sûrs, ce que seule la *commande* STOP fait.
 *
 * Retirés le même jour, dans un second temps : Solénoïde (= Vanne),
 * Laser (= Sortie numérique), Stroboscope (= Déclencheur flash) et
 * Capteur (= Entrée numérique). Même exécuteur, même pool de canaux,
 * mêmes champs -- seule l'étiquette changeait. Aucune broche n'est
 * devenue inatteignable : dans chaque paire, le bloc conservé partageait
 * déjà exactement le même pool (channelPools.ts). Ne sont PAS
 * supprimables pour cette raison, malgré un exécuteur partagé :
 * Déclencheur caméra, Cellule photoélectrique, Déclencheur externe et
 * Sortie impulsion, qui ont chacun leur propre pool de broches. */
export const BLOCKS: BlockDescriptor[] = [
  // ---- Contrôle ----
  /* Mode tir (2026-12-03) : Wi-Fi de la carte coupé pendant l'exécution, rallumé
   * à la fin, au STOP, ou au bout de shoot_max_min minutes (0 = sans limite) pour
   * que le téléphone puisse arrêter un programme sans fin -- les boutons de la
   * carte sont dans le boîtier.
   * Paramètre du Départ pour suivre le programme partout (fichier, brouillon,
   * envoi). Avec une prise connectée, ses commandes pendant le tir partent à
   * la fin (validate.ts le signale). */
  { typeName: "START", category: "control", labelKey: "block.START", ins: 0, outs: 1, singleton: true, defaultParams: { shoot_mode: "off", shoot_max_min: 5 }, fields: [
    { key: "shoot_mode", labelKey: "field.shoot_mode", kind: "select", options: [
      { value: "off", labelKey: "field.shoot_mode.off" },
      { value: "on", labelKey: "field.shoot_mode.on" },
    ] },
    { key: "shoot_max_min", labelKey: "field.shoot_max_min", kind: "number", showIf: (p) => p.shoot_mode === "on" },
  ] },
  { typeName: "END", category: "control", labelKey: "block.END", ins: 1, outs: 0, joinCapable: true, defaultParams: {}, fields: [] },
  { typeName: "LOOP", category: "control", labelKey: "block.LOOP", ins: 1, outs: 2, outPorts: ["continue", "done"], joinCapable: true, defaultParams: { count: 3 }, fields: [{ key: "count", labelKey: "field.count", kind: "number" }] },
  { typeName: "VARIABLE", category: "control", labelKey: "block.VARIABLE", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { mode: "constant", channel: "Entrée 1", value: 0 }, fields: [
    { key: "mode", labelKey: "field.mode", kind: "radio", options: [
      { value: "constant", labelKey: "field.mode.constant" },
      { value: "capture_digital", labelKey: "field.mode.capture_digital" },
      { value: "capture_analog", labelKey: "field.mode.capture_analog" },
    ] },
    { ...channel(), showIf: (p) => p.mode === "capture_digital" || p.mode === "capture_analog" },
    { key: "value", labelKey: "field.value", kind: "number", showIf: (p) => p.mode === "constant" },
  ] },
  { typeName: "COMPARE", category: "control", labelKey: "block.COMPARE", ins: 1, outs: 2, outPorts: ["true", "false"], joinCapable: true, valueIns: 1, valueOut: true, defaultParams: { operator: "gt", threshold: 500 }, fields: [{ key: "operator", labelKey: "field.operator", kind: "select", options: COMPARE_OPERATORS }, { key: "threshold", labelKey: "field.threshold", kind: "number" }] },
  /* Formule libre (2026-09-21, remplace le sélecteur ET/OU) : variables
   * a-d, "." = ET, "+" = OU, "!" = NON, parenthèses, précédence
   * ordinaire (ET avant OU) -- mêmes règles que tf_program_compiler.c's
   * parse_formula(). ins reste 1 dans le schéma de ports firmware (0/1
   * seulement), mais valuePortNames fait apparaître 4 handles nommés
   * a/b/c/d à la place du "in" générique -- voir BlockNode.tsx. */
  { typeName: "LOGIC", category: "control", labelKey: "block.LOGIC", ins: 1, outs: 2, outPorts: ["true", "false"], joinCapable: true, valueIns: -1, valueOut: true, valuePortNames: ["a", "b", "c", "d"], defaultParams: { formula: "a+b" }, fields: [{ key: "formula", labelKey: "field.formula", kind: "text" }] },
  { typeName: "NOT", category: "control", labelKey: "block.NOT", ins: 1, outs: 2, outPorts: ["true", "false"], joinCapable: true, valueIns: 1, valueOut: true, defaultParams: {}, fields: [] },
  { typeName: "MERGE", category: "control", labelKey: "block.MERGE", ins: 1, outs: 1, joinCapable: true, joinRace: true, defaultParams: {}, fields: [] },

  // ---- Temporel ----
  /* valueOut (2026-09-21) : "temps atteint" -- posé par scheduler_
   * on_timer_tick() au réveil du minuteur, pas par exec_delay() lui-même
   * (qui ne tourne qu'au début de l'attente) -- voir scheduler.c. */
  /* live (2026-11-02) : « réglable en prise de vue » -- le délai apparaît
   * dans le panneau Prise de vue, où on l'avance ou le recule en direct
   * (SET_TRIM). Sans effet côté firmware : tout DELAY accepte SET_TRIM. */
  { typeName: "DELAY", category: "time", labelKey: "block.DELAY", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { duration: 20, unit: "ms", live: "off" }, fields: [duration("duration", "field.duration"), { key: "live", labelKey: "field.live", kind: "select", options: [
    { value: "off", labelKey: "field.live.off" },
    { value: "on", labelKey: "field.live.on" },
  ] }] },
  /* Délai calculé (2026-11-02) : attend que l'objet mesuré par le
   * Chronomètre câblé en amont arrive à la cible -- firmware
   * exec_delay_calc(). « flash » choisit la sortie dont le retard
   * (table des flashs du programme) est retranché ; l'éditeur l'envoie
   * en "flash_latency" au moment de l'envoi (App.tsx, buildProgram). */
  { typeName: "DELAY_CALC", category: "time", labelKey: "block.DELAY_CALC", ins: 1, outs: 1, joinCapable: true, valueIns: 1, valueOut: true, defaultParams: { distance: 200, motion: "constant", flash: "none", correction: 0 }, fields: [
    { key: "distance", labelKey: "field.target_mm", kind: "number" },
    { key: "motion", labelKey: "field.motion", kind: "select", options: [
      { value: "constant", labelKey: "field.motion.constant" },
      { value: "fall", labelKey: "field.motion.fall" },
    ] },
    { key: "flash", labelKey: "field.compensate", kind: "select", options: [
      { value: "none", labelKey: "field.compensate.none" },
      ...["Flash 1", "Flash 2", "Flash 3", "Flash 4"].map((f) => ({ value: f, labelKey: f })),
      /* Électrovannes (2026-11-07) : le retard compensé est leur temps de réponse à l'ouverture. */
      ...["Vanne 1", "Vanne 2", "Vanne 3", "Vanne 4", "Vanne 5", "Vanne 6"].map((v) => ({ value: v, labelKey: v })),
    ] },
    { key: "correction", labelKey: "field.correction_us", kind: "number" },
  ] },

  // ---- Entrée ----
  /** ENTRÉE unifiée (2026-09-18, refonte "schéma logique" -- voir
   * CLAUDE.md) : remplace les cinq anciens blocs d'entrée (Entrée
   * numérique / Front d'entrée / Cellule photoélectrique / Trigger /
   * Capteur piézo), qui ne différaient que par l'étiquette et le pool de
   * canaux, jamais par le comportement. Applique le principe posé par
   * l'utilisateur : "un bloc se distingue par son comportement, pas par
   * son nom -- tout le reste est un préréglage" ; Type/Canal/Front sont
   * ce préréglage, pas cinq blocs séparés à maintenir en parallèle.
   *
   * `ins: 0` (2026-09-18) est revenu à `ins: 1` le 2026-09-21 (demande
   * explicite de l'utilisateur : "le bloc Entrée devrait avoir une
   * entrée"), après avoir trouvé en pratique que `ins: 0` n'était jamais
   * réellement implémenté côté moteur -- le firmware ne spawn un contexte
   * d'exécution qu'à un seul nœud (le DÉPART trouvé par le compilateur),
   * jamais à chaque nœud `ins: 0` ; un bloc Entrée sans fil entrant ne se
   * serait donc **jamais exécuté** sur du vrai matériel, malgré la
   * documentation "racine d'atteignabilité comme Départ" qui ne décrivait
   * qu'une vérification côté éditeur (validate.ts), pas un vrai
   * comportement moteur. Redevenu une étape "attendre un événement sur ce
   * canal" ordinaire à l'intérieur d'une séquence, comme ses cinq
   * prédécesseurs -- voir docs/11-reference-blocs.md §11.4. */
  { typeName: "INPUT", category: "input", labelKey: "block.INPUT", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { type: "contact", channel: "Entrée 1", front: "rising", tuning: "auto", gain: "1", threshold: 1650, pullup: "off" }, fields: [
    { key: "type", labelKey: "field.input_type", kind: "select", options: [
      { value: "auto", labelKey: "field.input_type.auto" },
      { value: "contact", labelKey: "field.input_type.contact" },
      { value: "photogate", labelKey: "field.input_type.photogate" },
      { value: "trigger", labelKey: "field.input_type.trigger" },
      { value: "piezo", labelKey: "field.input_type.piezo" },
    ] },
    channel(),
    { key: "front", labelKey: "field.edge", kind: "select", options: [
      { value: "rising", labelKey: "field.edge.rising" },
      { value: "falling", labelKey: "field.edge.falling" },
    ] },
    /* Carte V3 (2026-11-01) : par défaut le firmware règle gain, seuil et
     * tirage selon le capteur reconnu par sa résistance d'identification ;
     * « Manuel » impose ces trois valeurs (Graph.channel_input_* côté
     * firmware, appliquées par board_v3.c). Sans effet sur la DevKit. */
    { key: "tuning", labelKey: "field.tuning", kind: "select", options: [
      { value: "auto", labelKey: "field.tuning.auto" },
      { value: "manual", labelKey: "field.tuning.manual" },
    ] },
    { key: "gain", labelKey: "field.gain", kind: "select", showIf: (p) => p.tuning === "manual",
      options: ["1", "2", "4", "5", "8", "10", "16", "32"].map((g) => ({ value: g, labelKey: `field.gain.${g}` })) },
    { key: "threshold", labelKey: "field.threshold_mv", kind: "number", showIf: (p) => p.tuning === "manual" },
    { key: "pullup", labelKey: "field.pullup", kind: "select", showIf: (p) => p.tuning === "manual", options: [
      { value: "off", labelKey: "field.pullup.off" },
      { value: "on", labelKey: "field.pullup.on" },
    ] },
  ] },

  /* Chronomètre (2026-11-02) : temps entre un front sur l'entrée de départ
   * et le suivant sur l'entrée d'arrivée (firmware exec_chrono). Valeur =
   * temps en µs, vers Comparer ou un Délai calculé ; « dépassé » quand
   * l'arrivée ne vient pas dans l'attente maximale. distance = écart entre
   * les deux capteurs, pour la vitesse et le Délai calculé. */
  { typeName: "CHRONO", category: "input", labelKey: "block.CHRONO", ins: 1, outs: 2, outPorts: ["measured", "timeout"], joinCapable: true, valueOut: true, defaultParams: { channel: "Entrée 1", front: "rising", channel2: "Entrée 2", front2: "rising", duration: 1, unit: "s", distance: 50 }, fields: [
    channel("channel", "field.chrono_start"),
    { key: "front", labelKey: "field.edge", kind: "select", options: [
      { value: "rising", labelKey: "field.edge.rising" },
      { value: "falling", labelKey: "field.edge.falling" },
    ] },
    channel("channel2", "field.chrono_end"),
    { key: "front2", labelKey: "field.edge", kind: "select", options: [
      { value: "rising", labelKey: "field.edge.rising" },
      { value: "falling", labelKey: "field.edge.falling" },
    ] },
    duration("duration", "field.max_wait"),
    { key: "distance", labelKey: "field.gate_mm", kind: "number" },
  ] },

  // ---- Sortie ----
  { typeName: "SMART_PLUG", category: "special", labelKey: "block.SMART_PLUG", ins: 1, outs: 1, joinCapable: true, defaultParams: { plug: "", address: "", action: "off" }, fields: [{ key: "plug", labelKey: "field.plug", kind: "plug" }, { key: "address", labelKey: "field.plug_address", kind: "text", showIf: () => false },{ key: "action", labelKey: "field.plug_action", kind: "select", options: [{ value: "off", labelKey: "field.plug_action.off" }, { value: "on", labelKey: "field.plug_action.on" }] }] },
  { typeName: "DIGITAL_OUTPUT", category: "output", labelKey: "block.DIGITAL_OUTPUT", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Relais", state: "on", safeState: "off", duration: 100, unit: "ms", pulseWait: "off" }, fields: [channel(), stateField(true), ...pulseFields(), pulseWaitField(), { ...safeStateField(), showIf: (p) => p.state !== "pulse" }] },
  { typeName: "PULSE_OUTPUT", category: "output", labelKey: "block.PULSE_OUTPUT", ins: 1, outs: 1, joinCapable: true, defaultParams: { channel: "Sortie réserve", duration: 100, unit: "us" }, fields: [channel(), duration("duration", "field.duration")] },
  { typeName: "PWM", category: "output", labelKey: "block.PWM", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Servo", state: "on", duty: 7, freq: 50, safeState: "off", servo: "" }, fields: [channel(), stateField(), { key: "servo", labelKey: "field.servo", kind: "servo" }, { key: "duty", labelKey: "field.duty", kind: "number" }, { key: "freq", labelKey: "field.freq", kind: "number" }, safeStateField()] },

  // ---- Spécialisé ----
  { typeName: "VALVE", category: "special", labelKey: "block.VALVE", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Vanne 1", state: "on", safeState: "off", duration: 100, unit: "ms", pulseWait: "off", live: "off" }, fields: [channel(), stateField(true), ...pulseFields(), pulseWaitField(), liveField(), { ...safeStateField(), showIf: (p) => p.state !== "pulse" }] },
  /* Mêmes réglages que Vanne (2026-09-21, demande explicite) : champ État
   * on/off/Impulsion au lieu d'être toujours en impulsion fixe -- même
   * exécuteur firmware que Vanne/Sortie numérique (`exec_digital_output`)
   * désormais, plus `exec_pulse_output`. `state` par défaut à "pulse"
   * pour ne rien changer au comportement des programmes existants (avant
   * ce changement, ces deux blocs étaient *toujours* en impulsion). */
  { typeName: "FLASH_TRIGGER", category: "special", labelKey: "block.FLASH_TRIGGER", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Flash 1", state: "pulse", safeState: "off", duration: 100, unit: "us", pulseWait: "off", flashProfile: "none", flashPower: "1/16", live: "off" }, fields: [channel(), stateField(true), ...pulseFields(), pulseWaitField(), liveField(), { ...safeStateField(), showIf: (p) => p.state !== "pulse" }] },
  { typeName: "CAMERA_TRIGGER", category: "special", labelKey: "block.CAMERA_TRIGGER", ins: 1, outs: 1, joinCapable: true, valueOut: true, defaultParams: { channel: "Déclencheur", state: "pulse", safeState: "off", duration: 5, unit: "ms", pulseWait: "off" }, fields: [channel(), stateField(true), ...pulseFields(), pulseWaitField(), { ...safeStateField(), showIf: (p) => p.state !== "pulse" }] },
];

export const BLOCK_BY_TYPE: Record<string, BlockDescriptor> = Object.fromEntries(
  BLOCKS.map((b) => [b.typeName, b]),
);

export function blocksByCategory(cat: Category): BlockDescriptor[] {
  return BLOCKS.filter((b) => b.category === cat);
}
