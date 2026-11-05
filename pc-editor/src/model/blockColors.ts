/**
 * Couleurs de repérage d'un bloc (choix utilisateur, présentation seulement).
 * Stockées dans `ProgramNode.ui.color` sous forme de clé stable, jamais de
 * valeur CSS brute : changer le hex ici ne casse pas les fichiers existants.
 */

export const BLOCK_COLORS = [
  { key: "red", hex: "#e5484d" },
  { key: "orange", hex: "#f76b15" },
  { key: "yellow", hex: "#f5c400" },
  { key: "green", hex: "#30a46c" },
  { key: "teal", hex: "#12a594" },
  { key: "blue", hex: "#3e63dd" },
  { key: "purple", hex: "#8e4ec6" },
  { key: "pink", hex: "#d6409f" },
] as const;

export type BlockColorKey = (typeof BLOCK_COLORS)[number]["key"];

export function blockColorHex(key: string | undefined): string | undefined {
  return BLOCK_COLORS.find((c) => c.key === key)?.hex;
}
