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

const DIGITAL_READER_TYPES = new Set([
  "WAIT",
  "PHOTOGATE",
  "DIGITAL_INPUT",
  "INPUT_EDGE",
  "TRIGGER",
  "SENSOR",
  "PIEZO",
  "IF",
  "AND",
  "OR",
  "NOT",
]);
const ANALOG_READER_TYPES = new Set(["COMPARE"]);
const OUTPUT_TYPES = new Set([
  "DIGITAL_OUTPUT",
  "VALVE",
  "LASER",
  "SOLENOID",
  "PULSE_OUTPUT",
  "FLASH_TRIGGER",
  "CAMERA_TRIGGER",
  "STROBE",
  "PWM",
]);

export type ChannelInfo = { name: string; analog: boolean };

export function deriveChannels(nodes: BlockNode[]): { inputs: ChannelInfo[]; outputs: ChannelInfo[] } {
  const inputs = new Map<string, ChannelInfo>();
  const outputs = new Map<string, ChannelInfo>();

  for (const node of nodes) {
    const type = node.data.blockType;
    const channel = node.data.params.channel;
    const channelB = node.data.params.channelB;

    if (typeof channel === "string" && channel) {
      if (DIGITAL_READER_TYPES.has(type)) inputs.set(channel, { name: channel, analog: false });
      else if (ANALOG_READER_TYPES.has(type)) inputs.set(channel, { name: channel, analog: true });
      else if (OUTPUT_TYPES.has(type)) outputs.set(channel, { name: channel, analog: false });
    }
    if (typeof channelB === "string" && channelB && (type === "AND" || type === "OR")) {
      inputs.set(channelB, { name: channelB, analog: false });
    }
  }

  return {
    inputs: [...inputs.values()].sort((a, b) => a.name.localeCompare(b.name)),
    outputs: [...outputs.values()].sort((a, b) => a.name.localeCompare(b.name)),
  };
}
