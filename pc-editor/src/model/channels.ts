import type { BlockNode } from "./graphAdapter";

/**
 * Mirrors the channel-classification rules in
 * firmware/protocol/src/tf_program_compiler.c (§ "GET_INPUTS/SET_OUTPUT/
 * GET_LOG bookkeeping", decided 2026-09-17): which block types read a
 * channel (digitally or as an analog level) vs. drive one as an output.
 * There is no GET_CHANNELS wire command, so the editor derives the same
 * list from the graph it already has instead of asking the device.
 * Keep this in sync by hand with that file's is_digital_reader/
 * is_analog_reader/output type lists -- nothing enforces it automatically.
 */

/* IF/AND/OR/NOT étaient ici jusqu'au 2026-09-18 : ils lisaient un canal
 * matériel direct jusqu'au 2026-09-17, puis sont passés aux opérandes
 * câblés et n'ont plus de champ canal du tout (AND/OR ont en plus été
 * fusionnés dans LOGIC). SENSOR/LASER/SOLENOID/STROBE ont été retirés du
 * catalogue le même jour comme doublons purs. Les cinq anciens blocs
 * d'entrée (PHOTOGATE/DIGITAL_INPUT/INPUT_EDGE/TRIGGER/PIEZO) ont
 * ensuite été remplacés par le bloc INPUT unique de la refonte "schéma
 * logique" -- son champ canal reste classé pareil, quel que soit son
 * Type. VARIABLE en mode capture est le seul autre lecteur direct
 * restant -- traité à part ci-dessous, son pool dépendant de son propre
 * champ Mode. */
const DIGITAL_READER_TYPES = new Set(["INPUT", "CHRONO"]);
const OUTPUT_TYPES = new Set([
  "DIGITAL_OUTPUT",
  "VALVE",
  "PULSE_OUTPUT",
  "FLASH_TRIGGER",
  "CAMERA_TRIGGER",
  "PWM",
]);

export type ChannelInfo = { name: string; analog: boolean };

export function deriveChannels(nodes: BlockNode[]): { inputs: ChannelInfo[]; outputs: ChannelInfo[] } {
  const inputs = new Map<string, ChannelInfo>();
  const outputs = new Map<string, ChannelInfo>();

  for (const node of nodes) {
    const type = node.data.blockType;
    const channel = node.data.params.channel;

    if (typeof channel === "string" && channel) {
      if (DIGITAL_READER_TYPES.has(type)) inputs.set(channel, { name: channel, analog: false });
      else if (type === "VARIABLE") {
        /* Seul bloc dont le rôle dépend de ses params, pas de son type --
         * même règle que channelPools.ts. En mode Constante il n'a pas de
         * canal du tout, donc rien à classer. */
        if (node.data.params.mode === "capture_analog") inputs.set(channel, { name: channel, analog: true });
        else if (node.data.params.mode === "capture_digital") inputs.set(channel, { name: channel, analog: false });
      } else if (OUTPUT_TYPES.has(type)) outputs.set(channel, { name: channel, analog: false });
    }
    /* Chronomètre (2026-11-02) : son entrée de départ est "channel",
     * classée ci-dessus via DIGITAL_READER_TYPES ; l'arrivée est à part. */
    const arrival = node.data.params.channel2;
    if (type === "CHRONO" && typeof arrival === "string" && arrival) {
      inputs.set(arrival, { name: arrival, analog: false });
    }
  }

  return {
    inputs: [...inputs.values()].sort((a, b) => a.name.localeCompare(b.name)),
    outputs: [...outputs.values()].sort((a, b) => a.name.localeCompare(b.name)),
  };
}
