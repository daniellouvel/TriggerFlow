/** Correction en direct d'un délai : `trim` est ce que le contrôleur
 * applique en ce moment, `kept` la part déjà reportée dans le programme
 * ou la bibliothèque. Ce qui reste à garder = trim - kept. */
export type TrimState = { trim: number; kept: number };
export type TrimTable = Record<string, TrimState>;
export type KeepTarget = "program" | "library";

export function pendingTrim(s: TrimState | undefined): number {
  return s ? s.trim - s.kept : 0;
}
