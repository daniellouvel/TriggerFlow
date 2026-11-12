import { loadJSON, saveJSON } from "../storage.ts";
import type { LogEvent } from "../components/LogPanel.tsx";

/**
 * Carnet de séance (2026-11-12) : un enregistrement par séquence terminée, avec
 * le programme, la date, le journal de la séquence et une note libre. Gardé sur
 * ce poste (préférence locale, comme les autres réglages), et exportable en
 * Markdown pour le partager. Les 50 dernières séances sont conservées.
 */
export interface SessionRecord {
  id: string;
  date: string; // ISO 8601
  program: string;
  events: LogEvent[];
  note: string;
}

const KEY = "carnet";
export const CARNET_MAX = 50;

export function loadCarnet(): SessionRecord[] {
  const v = loadJSON<SessionRecord[]>(KEY);
  return Array.isArray(v) ? v : [];
}

export function saveCarnet(list: SessionRecord[]): void {
  saveJSON(KEY, list);
}

/** Journal de la dernière séquence seulement : à partir du dernier marqueur "start". */
export function sessionFromEvents(events: LogEvent[], program: string, now: Date = new Date()): SessionRecord | null {
  const lastStart = events.map((e) => e.kind).lastIndexOf("start");
  const run = lastStart >= 0 ? events.slice(lastStart) : events;
  if (run.length === 0) return null;
  return { id: `${now.getTime()}`, date: now.toISOString(), program, events: run, note: "" };
}

/** Carnet en Markdown, séance la plus récente en premier. */
export function carnetMarkdown(list: SessionRecord[]): string {
  const lines = ["# Carnet de séance TriggerFlow", ""];
  for (const s of list) {
    lines.push(`## ${s.date} — ${s.program}`, "");
    if (s.note.trim()) lines.push(s.note.trim(), "");
    lines.push("| Instant (µs) | Événement | Canal | Valeur |", "|---|---|---|---|");
    for (const e of s.events) {
      if (e.kind === "node_exec") continue;
      lines.push(`| ${e.tick} | ${e.kind} | ${e.channel ?? ""} | ${e.value ?? ""} |`);
    }
    lines.push("");
  }
  return lines.join("\n");
}
