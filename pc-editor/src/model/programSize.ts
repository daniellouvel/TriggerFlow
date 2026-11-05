import type { ProgramFile } from "./program";

/**
 * Taille d'un programme telle que le firmware la vérifie à l'envoi
 * (firmware/protocol/src/tf_commands.c : `program_len >= TF_RAW_PROGRAM_MAX_LEN`
 * refuse, avec TF_RAW_PROGRAM_MAX_LEN = 8192 octets) et compte en tokens
 * (firmware/protocol/src/tf_program_compiler.c : TF_COMPILE_MAX_TOKENS = 1600,
 * tokenizer type jsmn : chaque objet, tableau, clé et valeur compte pour 1).
 */

export const FW_MAX_PROGRAM_BYTES = 8192;
export const FW_MAX_PROGRAM_TOKENS = 1600;

const encoder = new TextEncoder();

export type ProgramSize = { bytes: number; tokens: number };

export function measureProgram(program: ProgramFile): ProgramSize {
  return {
    bytes: encoder.encode(JSON.stringify(program)).length,
    tokens: countTokens(program),
  };
}

function countTokens(value: unknown): number {
  if (value === null || typeof value !== "object") return 1;
  if (Array.isArray(value)) {
    return 1 + value.reduce<number>((sum, v) => sum + countTokens(v), 0);
  }
  return (
    1 +
    Object.entries(value as Record<string, unknown>).reduce<number>(
      (sum, [, v]) => sum + 1 + countTokens(v),
      0,
    )
  );
}

/** Niveau d'alerte : 'ok' jusqu'à 80 %, 'warn' jusqu'à 100 %, 'over' au-delà. */
export function sizeLevel(size: ProgramSize): "ok" | "warn" | "over" {
  const ratio = Math.max(size.bytes / FW_MAX_PROGRAM_BYTES, size.tokens / FW_MAX_PROGRAM_TOKENS);
  if (ratio > 1) return "over";
  if (ratio > 0.8) return "warn";
  return "ok";
}
