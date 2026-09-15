import { fr } from "./fr";

/**
 * Résolveur de traduction (docs/10-internationalisation.md §10.3). Le
 * français est la langue de référence : une clé manquante dans une future
 * langue retombe ici, jamais sur la clé brute affichée à l'écran.
 */
const TABLES: Record<string, Record<string, string>> = { fr };
let currentLocale = "fr";

export function setLocale(locale: string) {
  if (TABLES[locale]) currentLocale = locale;
}

export function t(key: string, vars?: Record<string, string | number>): string {
  const table = TABLES[currentLocale] ?? fr;
  let text = table[key] ?? fr[key] ?? key;
  if (vars) {
    for (const [k, v] of Object.entries(vars)) {
      text = text.replace(`{${k}}`, String(v));
    }
  }
  return text;
}
