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
  /** Sortie maintenue à 1 de `start` à `end` (µs). `end` est le changement
   * suivant, ou la fin de la séquence si la sortie reste allumée. */
  | { kind: "high"; start: number; end: number }
  | { kind: "input"; at: number }
  /** Attente d'un bloc DELAY : de son exécution (node_exec) à `end`. */
  | { kind: "delay"; start: number; end: number }
  /** Commande envoyée à une Prise connectée à l'instant `at` (2026-11-13) :
   * `on` = allumer (1) ou éteindre (0). Un instant, pas une durée. */
  | { kind: "plug"; at: number; on: boolean };

/** Ce qu'il faut savoir d'un bloc DELAY pour le tracer : son libellé de ligne
 * et sa durée en µs, lus dans le programme envoyé (pas dans le journal). */
export interface DelayInfo {
  label: string;
  durationUs: number;
  /** Couleur de repérage du bloc (hex), si l'utilisateur en a mis une. */
  color?: string;
}

/** Ce qu'il faut savoir d'un bloc Prise connectée : le nom de sa prise (ligne
 * du chronogramme) et sa couleur (2026-11-13). */
export interface PlugInfo {
  label: string;
  color?: string;
}

export interface ChronoRow {
  channel: string;
  marks: ChronoMark[];
  /** Couleur de la ligne (celle du bloc qui pilote ce canal ou du DELAY). */
  color?: string;
}

export interface Chronogram {
  rows: ChronoRow[];
  /** Durée couverte, en µs, pour l'échelle de temps (au moins 1). */
  span: number;
}

/* `delays` associe l'index compilé d'un bloc DELAY (node_index) à sa ligne.
 * Un DELAY n'a pas d'action sur une broche : seul son node_exec le signale,
 * donc sans cette table il n'apparaît pas dans le chronogramme. */
export function buildChronogram(
  events: LogEvent[],
  delays: Map<number, DelayInfo> = new Map(),
  channelColors: Map<string, string> = new Map(),
  plugs: Map<number, PlugInfo> = new Map(),
): Chronogram {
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
  const levels: { channel: string; at: number; on: boolean }[] = [];
  for (const e of run) {
    if (e.kind === "node_exec") {
      const d = e.node_index !== undefined ? delays.get(e.node_index) : undefined;
      if (d) {
        const at = e.tick - base;
        const row = rowFor(d.label);
        row.color = d.color;
        row.marks.push({ kind: "delay", start: at, end: at + d.durationUs });
        span = Math.max(span, at + d.durationUs);
      }
      continue;
    }
    if (e.kind === "plug") {
      /* Une commande de prise : repérée par son bloc (node_index), tracée sur la
       * ligne de sa prise. Sans bloc connu, elle n'apparaît pas. */
      const p = e.node_index !== undefined ? plugs.get(e.node_index) : undefined;
      if (p) {
        const at = e.tick - base;
        const row = rowFor(p.label);
        row.color = p.color;
        row.marks.push({ kind: "plug", at, on: (e.value ?? 0) !== 0 });
        span = Math.max(span, at);
      }
      continue;
    }
    if (e.channel === undefined || e.channel === "") continue;
    const at = e.tick - base;
    if (e.kind === "pulse") {
      const width = Math.max(0, e.value ?? 0);
      rowFor(e.channel).marks.push({ kind: "pulse", start: at, width });
      span = Math.max(span, at + width);
    } else if (e.kind === "output") {
      rowFor(e.channel); // la ligne suit l'ordre d'apparition dans le journal
      levels.push({ channel: e.channel, at, on: (e.value ?? 0) !== 0 });
      span = Math.max(span, at);
    } else if (e.kind === "input") {
      rowFor(e.channel).marks.push({ kind: "input", at });
      span = Math.max(span, at);
    }
  }

  /* Un niveau devient une bande « à 1 » jusqu'au changement suivant. Sans
   * ce calcul, on ne voyait que l'instant d'allumage : une sortie maintenue
   * pendant une seconde ne se distinguait pas d'une sortie coupée aussitôt. */
  for (const channel of new Set(levels.map((l) => l.channel))) {
    const changes = levels.filter((l) => l.channel === channel);
    const row = rowFor(channel);
    changes.forEach((l, i) => {
      if (!l.on) return;
      const next = changes[i + 1];
      const end = next ? next.at : span;
      row.marks.push({ kind: "high", start: l.at, end: Math.max(end, l.at) });
    });
  }

  /* Couleur de canal : tous les blocs qui pilotent un même canal partagent la
   * couleur de ce canal (choisie sur l'un d'eux), comme dans le canevas. */
  for (const row of rows.values()) {
    const color = channelColors.get(row.channel);
    if (row.color === undefined && color !== undefined) row.color = color;
  }
  return { rows: [...rows.values()], span };
}
