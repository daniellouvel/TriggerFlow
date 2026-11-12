/**
 * Pools de canaux réels (docs/03-architecture-materielle.md §3.6, la
 * révision la plus récente du brochage de référence -- pas §3.2, plus
 * ancien et remplacé). Décidé avec l'utilisateur le 2026-09-17 : c'est la
 * première fois que le champ "canal" d'un bloc est limité à une liste
 * fermée plutôt qu'un texte libre, exactement la décision que CLAUDE.md
 * réservait à la Phase 6/au vrai mapping GPIO -- ce fichier reste
 * volontairement côté éditeur (aucun registre firmware indépendant d'un
 * programme, toujours pas -- voir CLAUDE.md).
 *
 * Chaque pool correspond à un groupe de broches physiquement distinct
 * (driver différent, isolation différente) ; plusieurs types de blocs
 * peuvent partager le même pool quand ils sont électriquement la même
 * chose (Vanne et Sortie impulsion passaient par le même pool générique,
 * par ex.). Les alias qui partageaient un pool avec un autre bloc
 * (SOLENOID/LASER/STROBE/SENSOR) ont été retirés du catalogue le
 * 2026-09-18 -- leur pool reste atteignable via le bloc conservé.
 */

export type ChannelPoolId =
  | "vanne"
  | "flash"
  | "camera"
  | "generic_out"
  | "pwm"
  | "photogate"
  | "trigger"
  | "generic_in"
  | "analog";

interface ChannelPool {
  prefix: string;
  count: number;
  /** Noms explicites, quand « préfixe + numéro » ne décrit pas la broche. */
  names?: string[];
}

/* Carte principale TriggerFlow V3 (2026-11-01) : ces noms sont ceux que le
 * firmware relie à une broche fixe (firmware/hal/esp32s3/board_pins.c) --
 * les deux listes doivent rester identiques. Les six entrées RJ45 sont
 * universelles (même comparateur pour photo, son, module ou contact), d'où
 * un seul jeu de noms « Entrée 1-6 » pour tous les types d'entrée. */
export const CHANNEL_POOLS: Record<ChannelPoolId, ChannelPool> = {
  vanne: { prefix: "Vanne", count: 6 }, // IO48/47/21/14/13/12, MOSFET
  flash: { prefix: "Flash", count: 4 }, // IO42/41/40/39, opto-isolé, RMT
  camera: { prefix: "Caméra", count: 2, names: ["Déclencheur", "Mise au point"] }, // IO2/IO1, opto-isolé
  // Sur l'expandeur MCP23017 (GPA7 et GPB1) : une écriture I2C de ~0,1 ms,
  // très bien pour un relais, jamais pour une sortie minutée finement.
  generic_out: { prefix: "Sortie", count: 2, names: ["Relais", "Sortie réserve"] },
  // Une seule sortie PWM sur la carte V3 : le servo (IO38, tampon 5 V).
  pwm: { prefix: "Servo", count: 1, names: ["Servo"] },
  photogate: { prefix: "Entrée", count: 6 }, // IO4/5/6/7/15/16, TLV3501
  trigger: { prefix: "Entrée", count: 6 },
  generic_in: { prefix: "Entrée", count: 6 },
  // Aucune entrée analogique utilisateur sur la carte V3 (l'ADC de l'ESP32
  // ne sert qu'à mesurer le +5V) : liste gardée pour la DevKit.
  analog: { prefix: "Analogique", count: 3 },
};

/** IF/COMPARE/LOGIC/NOT n'ont plus d'entrée ici depuis le 2026-09-17 :
 * ils lisent maintenant un fil de valeur câblé (VARIABLE ou un autre
 * bloc logique), plus un canal matériel direct -- voir docs/11 §11.1/§11.2.
 *
 * INPUT (2026-09-18, refonte "schéma logique") n'a pas d'entrée ici non
 * plus -- son pool dépend de son propre champ Type, pas seulement de son
 * type de bloc, même mécanisme que VARIABLE ci-dessous. Il remplace les
 * anciennes entrées PHOTOGATE/TRIGGER/DIGITAL_INPUT/INPUT_EDGE. */
export const BLOCK_TYPE_TO_POOL: Partial<Record<string, ChannelPoolId>> = {
  VALVE: "vanne",
  FLASH_TRIGGER: "flash",
  CAMERA_TRIGGER: "camera",
  DIGITAL_OUTPUT: "generic_out",
  PULSE_OUTPUT: "generic_out",
  PWM: "pwm",
  CHRONO: "generic_in", // ses deux champs canal (départ, arrivée)
};

function channelNames(pool: ChannelPool): string[] {
  if (pool.names) return pool.names;
  return Array.from({ length: pool.count }, (_, i) => `${pool.prefix} ${i + 1}`);
}

/** Liste fermée de noms de canaux valides pour ce bloc, ou null si ce
 * type n'a pas (encore) de pool assigné -- dans ce cas le champ reste en
 * texte libre (PropertiesPanel.tsx). VARIABLE est le seul bloc dont le
 * pool dépend de ses propres params plutôt que seulement de son type
 * (mode "capture_digital"/"capture_analog" choisit le pool ; "constant"
 * n'a pas de canal du tout, géré par showIf côté PropertiesPanel). */
export function channelOptionsFor(blockType: string, params?: Record<string, unknown>): string[] | null {
  if (blockType === "VARIABLE") {
    if (params?.mode === "capture_analog") return channelNames(CHANNEL_POOLS.analog);
    if (params?.mode === "capture_digital") return channelNames(CHANNEL_POOLS.generic_in);
    return null;
  }
  if (blockType === "INPUT") {
    if (params?.type === "photogate") return channelNames(CHANNEL_POOLS.photogate);
    if (params?.type === "trigger") return channelNames(CHANNEL_POOLS.trigger);
    /* "piezo", "contact" et les autres : sur la carte V3 tous les capteurs
     * passent par les mêmes six entrées RJ45 universelles (2026-11-01) --
     * le piézo n'est plus en texte libre. */
    return channelNames(CHANNEL_POOLS.generic_in);
  }
  const poolId = BLOCK_TYPE_TO_POOL[blockType];
  if (!poolId) return null;
  return channelNames(CHANNEL_POOLS[poolId]);
}

/* Broches des six entrées RJ45 de la carte V3, dans l'ordre des noms « Entrée n »
 * (hardware/docs/BROCHAGE.md §1 : TLV_OUT_1 à TLV_OUT_6). Le nom du canal reste
 * « Entrée n » ; seule son étiquette à l'écran change (2026-11-12). */
const INPUT_JACK_GPIO = ["IO4", "IO5", "IO6", "IO7", "IO15", "IO16"];

/** Étiquette affichée d'un canal : « Entrée 2 — RJ45 2 · IO5 » pour une prise
 * capteur, le nom tel quel sinon. La valeur enregistrée reste le nom. */
export function channelLabel(name: string, labels: Record<string, string> = {}): string {
  const personal = labels[name]?.trim();
  if (personal) return `${personal} (${name})`;
  const m = /^Entrée (\d)$/.exec(name);
  if (!m) return name;
  const index = Number(m[1]) - 1;
  const gpio = INPUT_JACK_GPIO[index];
  return gpio ? `${name} — RJ45 ${m[1]} · ${gpio}` : name;
}

export function defaultChannelFor(blockType: string, fallback: string): string {
  const options = channelOptionsFor(blockType);
  return options ? options[0] : fallback;
}
