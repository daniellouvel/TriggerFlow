/**
 * Thin localStorage wrapper -- every call is defensive (private browsing,
 * quota errors, or a viewer with storage disabled entirely can all throw)
 * so a persistence failure never breaks the editor, it just means that
 * one save/load silently didn't happen.
 */
const PREFIX = "triggerflow.";

export function loadJSON<T>(key: string): T | null {
  try {
    const raw = localStorage.getItem(PREFIX + key);
    return raw ? (JSON.parse(raw) as T) : null;
  } catch {
    return null;
  }
}

export function saveJSON(key: string, value: unknown): void {
  try {
    localStorage.setItem(PREFIX + key, JSON.stringify(value));
  } catch {
    /* private browsing / quota exceeded / storage disabled -- non-fatal */
  }
}
