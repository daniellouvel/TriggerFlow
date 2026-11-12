import type { LogEvent } from "../components/LogPanel.tsx";

/**
 * Chronogramme de la dernière séquence (2026-11-12), construit à partir du
 * journal que la carte renvoie par GET_LOG. Pur : ne lit ni le DOM ni le
 * réseau, pour être testé sans carte.
 *
 * Les instants sont ceux du firmware, en µs depuis le démarrage de la
 * séquence (le marqueur "start" remet la base à zéro). Un canal sans
 * événement n'apparaît pas. Les événements sans canal (Chronomètre, Délai
 * calculé, traces de blocs) ne sont pas tracés ici : ils restent dans le
 * journal.
 */
export type ChronoMark =
  | { kind: "pulse"; start: number; width: number }
  | { kind: "level"; at: number; on: boolean }
  | { kind: "input"; at: number };

export interface ChronoRow {
  channel: string;
  marks: ChronoMark[];
}

export interface Chronogram {
  rows: ChronoRow[];
  /** Durée couverte, en µs, pour l'échelle de temps (au moins 1). */
  span: number;
}

export function buildChronogram(events: LogEvent[]): Chronogram {
  // Dernière séquence seulement : on repart du dernier marqueur "start".
  const lastStart = events.map((e) => e.kind).lastIndexOf("start");
  const run = lastStart >= 0 ? events.slice(lastStart) : events;
  const base = lastStart >= 0 ? events[lastStart].tick : 0;

  const rows = new Map<string, ChronoRow>();
  const rowFor = (channel: string) => {
    let row = rows.get(channel);
    if (!row) {
      row = { channel, marks: [] };
      rows.set(channel, row);
    }
    return row;
  };

  let span = 1;
  for (const e of run) {
    if (e.channel === undefined || e.channel === "") continue;
    const at = e.tick - base;
    if (e.kind === "pulse") {
      const width = Math.max(0, e.value ?? 0);
      rowFor(e.channel).marks.push({ kind: "pulse", start: at, width });
      span = Math.max(span, at + width);
    } else if (e.kind === "output") {
      rowFor(e.channel).marks.push({ kind: "level", at, on: (e.value ?? 0) !== 0 });
      span = Math.max(span, at);
    } else if (e.kind === "input") {
      rowFor(e.channel).marks.push({ kind: "input", at });
      span = Math.max(span, at);
    }
  }

  return { rows: [...rows.values()], span };
}
