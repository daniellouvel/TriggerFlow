import type { ProgramFile } from "../model/program";
import { encodeFrame, decodeFrame, FrameType, type DecodeResult } from "./framing.ts";

/**
 * Command envelopes matching docs/04-protocole-communication.md §4.4 and
 * the firmware dispatcher (firmware/protocol/src/tf_commands.c): a JSON
 * object with a "cmd" field, wrapped in a TF_FRAME_JSON frame.
 */

const encoder = new TextEncoder();
const decoder = new TextDecoder();

/** Must match GET_INFO's protocol_version response from
 * firmware/protocol/src/tf_commands.c. docs/04-protocole-communication.md
 * §4.5 requires checking this before any UPLOAD_PROGRAM -- the GUI must
 * refuse/warn on a major incompatibility rather than send a program the
 * firmware might not understand. */
export const EXPECTED_PROTOCOL_VERSION = 1;

function jsonFrame(obj: unknown): Uint8Array {
  return encodeFrame(FrameType.JSON, encoder.encode(JSON.stringify(obj)));
}

export function connectFrame(): Uint8Array {
  return jsonFrame({ cmd: "CONNECT" });
}

export function getInfoFrame(): Uint8Array {
  return jsonFrame({ cmd: "GET_INFO" });
}

export function getStatusFrame(): Uint8Array {
  return jsonFrame({ cmd: "GET_STATUS" });
}

/** Classe de chaque bloc du programme chargé (lecture seule, firmware 0.3.12) :
 * `{ok, plan:[{node, class: "static"|"event"|"dynamic"|"none", ref, offset_us, armable}]}`,
 * `node` étant la position du bloc dans le programme envoyé. Calculé par le firmware :
 * l'éditeur ne refait pas l'analyse. */
export function getPlanFrame(): Uint8Array {
  return jsonFrame({ cmd: "GET_PLAN" });
}

export function uploadProgramFrame(program: ProgramFile): Uint8Array {
  return jsonFrame({ cmd: "UPLOAD_PROGRAM", program });
}

/** Returns the exact JSON the device is currently running, as uploaded
 * (firmware/protocol/src/tf_commands.c keeps the raw bytes, byte-for-byte
 * -- see test_io_and_log.c's roundtrip check). */
export function downloadProgramFrame(): Uint8Array {
  return jsonFrame({ cmd: "DOWNLOAD_PROGRAM" });
}

export function startFrame(): Uint8Array {
  return jsonFrame({ cmd: "START" });
}

export function stopFrame(): Uint8Array {
  return jsonFrame({ cmd: "STOP" });
}

/** Suspend l'exécution en cours, temps restant de chaque délai préservé
 * exactement (décidé le 2026-09-16, voir firmware/README.md). */
export function pauseFrame(): Uint8Array {
  return jsonFrame({ cmd: "PAUSE" });
}

/** Reprend une séquence en PAUSE -- chaque délai repart avec exactement
 * le temps qu'il lui restait. */
export function resumeFrame(): Uint8Array {
  return jsonFrame({ cmd: "RESUME" });
}

export function resetFrame(): Uint8Array {
  return jsonFrame({ cmd: "RESET" });
}

export function getInputsFrame(): Uint8Array {
  return jsonFrame({ cmd: "GET_INPUTS" });
}

/** Niveau réel des sorties numériques du programme (lecture seule, 2026-11-15). */
export function getOutputsFrame(): Uint8Array {
  return jsonFrame({ cmd: "GET_OUTPUTS" });
}

/** Capteur détecté sur chaque entrée de la carte V3 (lecture seule, 2026-11-18). */
export function getSensorsFrame(): Uint8Array {
  return jsonFrame({ cmd: "GET_SENSORS" });
}

/** Commande manuelle d'une prise du programme, hors séquence (2026-11-15). */
export function setPlugFrame(address: string, on: boolean): Uint8Array {
  return jsonFrame({ cmd: "SET_PLUG", address, action: on ? "on" : "off" });
}

/** Manual mode only -- refused by the device while a sequence is active
 * (docs/04-protocole-communication.md §4.4). */
export function setOutputFrame(channel: string, state: "on" | "off"): Uint8Array {
  return jsonFrame({ cmd: "SET_OUTPUT", channel, state });
}

export function getLogFrame(): Uint8Array {
  return jsonFrame({ cmd: "GET_LOG" });
}

/** Carte V3 seulement, hors séquence (2026-11-02) : niveau mini et maxi du
 * signal d'une entrée, après son gain, trouvés en balayant le seuil du
 * comparateur (firmware/protocol/include/tf_input_test.h). Bloque ~0,4 s. */
export function probeInputFrame(input: number, gain: number, pullup: boolean): Uint8Array {
  return jsonFrame({ cmd: "PROBE_INPUT", input, gain, pullup });
}

/** Arme le compteur de fronts d'une entrée à ce seuil : pour vérifier
 * qu'un vrai évènement (ballon, goutte, claquement) déclenche bien. */
export function watchInputFrame(
  input: number,
  gain: number,
  pullup: boolean,
  thresholdMv: number,
  edge: "rising" | "falling",
): Uint8Array {
  return jsonFrame({ cmd: "WATCH_INPUT", input, gain, pullup, threshold_mv: thresholdMv, edge });
}

export function watchStatusFrame(): Uint8Array {
  return jsonFrame({ cmd: "WATCH_STATUS" });
}

export function watchStopFrame(): Uint8Array {
  return jsonFrame({ cmd: "WATCH_STOP" });
}

/** Un éclair d'une série d'étalonnage (2026-11-02, carte V3, hors
 * séquence) : impulsion sur `output`, puis temps jusqu'au front du capteur
 * de lumière branché sur `input` -> `latency_us`. */
export function flashTestFrame(o: {
  output: string;
  input: number;
  thresholdMv: number;
  edge: "rising" | "falling";
  pulseUs: number;
  timeoutMs: number;
}): Uint8Array {
  return jsonFrame({
    cmd: "FLASH_TEST",
    output: o.output,
    input: o.input,
    threshold_mv: o.thresholdMv,
    edge: o.edge,
    pulse_us: o.pulseUs,
    timeout_ms: o.timeoutMs,
  });
}

/** Correction en direct d'un Délai ou d'un Délai calculé (2026-11-02),
 * acceptée même pendant une séquence. `node` = position du bloc dans le
 * programme envoyé (même index que node_index de GET_LOG). Perdue au
 * prochain envoi du programme. */
/** Identifiants Wi-Fi de la carte, pour les prises connectées (2026-11-13). Le mot de passe
 * n'est jamais renvoyé par la carte. */
export function setWifiFrame(ssid: string, password: string, ip: string, mask: string): Uint8Array {
  return jsonFrame({ cmd: "SET_WIFI", ssid, password, ip, mask });
}

/** Réglages d'une prise connectée, envoyés par la carte sur son réseau (2026-11-13). */
export function plugConfigFrame(address: string, driver: string, settings: Record<string, boolean | string>): Uint8Array {
  return jsonFrame({ cmd: "PLUG_CONFIG", address, driver, settings });
}

/** La carte interroge une prise (lecture seule), pour dire si elle répond (2026-11-13). */
export function pingPlugFrame(address: string): Uint8Array {
  return jsonFrame({ cmd: "PING_PLUG", address });
}

/** Nom du réseau et adresse de la carte, pour pré-remplir « Wi-Fi de la carte » (2026-11-13). */
export function getWifiFrame(): Uint8Array {
  return jsonFrame({ cmd: "GET_WIFI" });
}

export function setTrimFrame(node: number, trimUs: number): Uint8Array {
  return jsonFrame({ cmd: "SET_TRIM", node, trim_us: trimUs });
}

/** Decodes one response frame's JSON payload. Throws if the frame isn't a
 * complete, valid TF_FRAME_JSON/ACK frame -- callers on a real transport
 * should buffer bytes until decodeFrame() stops returning "incomplete"
 * before calling this. */
export function decodeResponse(bytes: Uint8Array): { ok: boolean; [key: string]: unknown } {
  const result: DecodeResult = decodeFrame(bytes);
  if (!result.ok) {
    throw new Error(`invalid response frame: ${result.reason}`);
  }
  return JSON.parse(decoder.decode(result.payload));
}

/* Mise à jour firmware par USB (2026-11-06, docs/04 §4.8). */
export function updateBeginFrame(size: number, crc32: number): Uint8Array {
  return jsonFrame({ cmd: "UPDATE_BEGIN", size, crc32 });
}

export function updateChunkFrame(offset: number, dataBase64: string): Uint8Array {
  return jsonFrame({ cmd: "UPDATE_CHUNK", offset, data: dataBase64 });
}

export function updateEndFrame(): Uint8Array {
  return jsonFrame({ cmd: "UPDATE_END" });
}
