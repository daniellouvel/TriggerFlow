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
}

export const CHANNEL_POOLS: Record<ChannelPoolId, ChannelPool> = {
  vanne: { prefix: "Vanne", count: 6 }, // GPIO15-18/21/47, driver MOSFET dédié
  flash: { prefix: "Flash", count: 4 }, // GPIO10-13, opto-isolé
  camera: { prefix: "Caméra", count: 1 }, // GPIO14, opto-isolé
  generic_out: { prefix: "Sortie", count: 8 }, // expandeur I2C U2 GPB0-7
  // Pool séparé de generic_out, pas un sous-ensemble validé à part : MCPWM
  // n'a que 6 opérateurs au total sur la puce (2 groupes x 3, hal_esp32s3.c
  // TF_ESP32S3_PWM_MAX_CONCURRENT). Un 7e canal PWM échoue en silence côté
  // firmware (hal_pwm_write() no-op, aucune erreur ni log) -- corrigé côté
  // éditeur le 2026-09-21 en limitant la liste fermée à 6 plutôt que de
  // laisser PWM piocher dans les 8 noms de generic_out.
  pwm: { prefix: "Sortie", count: 6 },
  photogate: { prefix: "Photogate", count: 2 }, // GPIO6-7, comparateur dédié
  trigger: { prefix: "Trigger", count: 2 }, // GPIO8-9, opto-isolé
  generic_in: { prefix: "Entrée", count: 8 }, // expandeur I2C U2 GPA0-7
  analog: { prefix: "Analogique", count: 3 }, // GPIO1/2/4, ADC1 générique
};

/** PIEZO n'a volontairement aucune entrée ici -- docs/03 §3.6 ne lui
 * réserve plus de pool dédié (contrairement à l'ancien §3.2), et aucune
 * décision de repli n'a encore été prise (2026-09-17). Son champ canal
 * reste donc en texte libre tant que ce n'est pas tranché.
 *
 * IF/COMPARE/LOGIC/NOT n'ont plus d'entrée ici depuis le 2026-09-17 :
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
};

function channelNames(pool: ChannelPool): string[] {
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
    /* "piezo" : docs/03 §3.6 ne lui réserve plus de pool dédié -- texte
     * libre, même statut que l'ancien bloc PIEZO. "contact" (le
     * préréglage générique) utilise le pool d'entrées numériques. */
    if (params?.type === "piezo") return null;
    return channelNames(CHANNEL_POOLS.generic_in);
  }
  const poolId = BLOCK_TYPE_TO_POOL[blockType];
  if (!poolId) return null;
  return channelNames(CHANNEL_POOLS[poolId]);
}

export function defaultChannelFor(blockType: string, fallback: string): string {
  const options = channelOptionsFor(blockType);
  return options ? options[0] : fallback;
}
