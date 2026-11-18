import { useCallback, useEffect, useState } from "react";
import { loadJSON, saveJSON } from "../storage.ts";
import { BLOCK_BY_TYPE } from "./blocks.ts";

/**
 * Valeurs par défaut choisies par l'utilisateur pour les nouveaux blocs
 * (2026-11-12), par exemple « Attendre la fin de l'impulsion » ou « Réglable
 * en prise de vue » : `{ VALVE: { pulseWait: "on" } }`.
 *
 * Préférence locale à ce navigateur, comme la visibilité des blocs : elle ne
 * change pas les programmes déjà enregistrés, seulement les blocs posés après.
 * Une valeur n'est retenue que si le bloc a bien ce champ et que la valeur
 * figure parmi ses options (une entrée inconnue est ignorée, jamais envoyée).
 */
export type BlockDefaults = Record<string, Record<string, string>>;

const STORAGE_KEY = "blockDefaults";

export function loadBlockDefaults(): BlockDefaults {
  const v = loadJSON<BlockDefaults>(STORAGE_KEY);
  return v && typeof v === "object" && !Array.isArray(v) ? v : {};
}

/** Réglages qu'on peut fixer par défaut : seuls ceux-ci (le canal et l'état
 * restent choisis bloc par bloc). */
export const CONFIGURABLE_KEYS = ["pulseWait", "live", "duration", "unit", "duty", "freq", "tuning", "type"] as const;

/** Champs réglables par bloc : ceux de CONFIGURABLE_KEYS que le bloc possède, en liste
 * (avec options) ou en nombre (refonte, 2026-11-15 : durée, fréquence, rapport). */
export function configurableFields(blockType: string) {
  const block = BLOCK_BY_TYPE[blockType];
  return (block?.fields ?? []).filter(
    (f) =>
      (CONFIGURABLE_KEYS as readonly string[]).includes(f.key) &&
      ((f.kind === "select" && f.options !== undefined) || f.kind === "number"),
  );
}

/** Paramètres par défaut d'un bloc, avec les préférences de l'utilisateur appliquées. */
export function withBlockDefaults(blockType: string, base: Record<string, unknown>, defaults?: BlockDefaults) {
  const own = defaults?.[blockType];
  if (!own) return base;
  const out: Record<string, unknown> = { ...base };
  for (const field of configurableFields(blockType)) {
    const value = own[field.key];
    if (value === undefined) continue;
    if (field.kind === "number") {
      const n = Number(value);
      if (value.trim() !== "" && Number.isFinite(n)) out[field.key] = n;
    } else if (field.options?.some((o) => o.value === value)) {
      out[field.key] = value;
    }
  }
  return out;
}

/** Préférences de valeurs par défaut, persistées ; setDefault/resetDefaults les modifient. */
export function useBlockDefaults() {
  const [defaults, setDefaults] = useState<BlockDefaults>(() => loadBlockDefaults());

  useEffect(() => {
    saveJSON(STORAGE_KEY, defaults);
  }, [defaults]);

  const setDefault = useCallback((blockType: string, key: string, value: string) => {
    setDefaults((prev) => ({ ...prev, [blockType]: { ...prev[blockType], [key]: value } }));
  }, []);

  const resetDefaults = useCallback(() => setDefaults({}), []);

  return { defaults, setDefault, resetDefaults };
}
