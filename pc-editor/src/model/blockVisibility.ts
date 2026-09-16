import { useCallback, useEffect, useState } from "react";
import { loadJSON, saveJSON } from "../storage";

/**
 * Which block types are hidden from the palette -- a per-viewer UI
 * preference (decluttering the palette for whichever subset of blocks a
 * given project actually uses), stored in the browser, never part of the
 * exported program itself (docs/05-format-programme.md's program format
 * has no concept of this).
 */
const STORAGE_KEY = "hiddenBlocks";

export function useHiddenBlocks() {
  const [hidden, setHidden] = useState<Set<string>>(
    () => new Set(loadJSON<string[]>(STORAGE_KEY) ?? []),
  );

  useEffect(() => {
    saveJSON(STORAGE_KEY, [...hidden]);
  }, [hidden]);

  const toggle = useCallback((typeName: string) => {
    setHidden((prev) => {
      const next = new Set(prev);
      if (next.has(typeName)) next.delete(typeName);
      else next.add(typeName);
      return next;
    });
  }, []);

  const showAll = useCallback(() => setHidden(new Set()), []);

  return { hidden, toggle, showAll };
}
