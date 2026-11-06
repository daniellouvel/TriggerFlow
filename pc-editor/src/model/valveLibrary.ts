import { loadJSON, saveJSON } from "../storage";

/**
 * Bibliothèque des modèles d'électrovanne (2026-11-06). Un modèle porte son
 * temps de réponse à l'ouverture. Elle vit dans ce navigateur, comme celle des
 * flashs ; le bloc Vanne recopie le temps choisi dans son propre programme.
 */
export interface ValveProfile {
  id: string;
  name: string;
  openMs: number;
  /** Sortie par défaut du modèle (« Vanne 1 »… « Vanne 6 »), reprise par le bloc. Absente = aucune. */
  output?: string;
}

export const NO_VALVE = "none";
const STORAGE_KEY = "valveLibrary";

export function loadValveLibrary(): ValveProfile[] {
  const lib = loadJSON<ValveProfile[]>(STORAGE_KEY);
  return Array.isArray(lib)
    ? lib.filter((v) => v && typeof v.id === "string" && typeof v.name === "string" && typeof v.openMs === "number")
    : [];
}

export function saveValveLibrary(lib: ValveProfile[]): void {
  saveJSON(STORAGE_KEY, lib);
}

/** Lit un fichier de bibliothèque exporté. null si le contenu n'est pas une bibliothèque valide. */
export function parseValveLibrary(text: string): ValveProfile[] | null {
  try {
    const data = JSON.parse(text);
    if (!Array.isArray(data)) return null;
    const lib = data.filter(
      (v): v is ValveProfile =>
        !!v && typeof v.id === "string" && typeof v.name === "string" && typeof v.openMs === "number" && v.openMs >= 0,
    );
    return lib.length === data.length ? lib : null;
  } catch {
    return null;
  }
}

/** Télécharge la bibliothèque au format JSON (même principe que l'export des flashs). */
export function saveValveLibraryFile(lib: ValveProfile[]): void {
  const blob = new Blob([JSON.stringify(lib, null, 2)], { type: "application/json" });
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  a.download = "electrovannes.tfvalve.json";
  a.click();
  URL.revokeObjectURL(url);
}
