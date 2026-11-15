import { useState } from "react";
import { t } from "../i18n";
import { ChronogramPanel } from "./ChronogramPanel.tsx";
import type { DelayInfo, PlugInfo } from "../model/chronogram.ts";

/** channel/value are absent for "node_exec" (App.tsx's node-highlighting
 * signal, carries node_index instead -- see tf_event_log.h) -- filtered
 * out of this panel's display below, a human reading the journal cares
 * about hardware actions, not every control-flow step. */
export type LogEvent = { tick: number; kind: string; channel?: string; value?: number; node_index?: number; address?: string };

interface Props {
  /** Onglet affiché à l'ouverture, choisi dans Affichage (2026-11-15). */
  initialView?: "journal" | "chrono";
  connected: boolean;
  events: LogEvent[];
  onRefresh: () => void;
  onClear: () => void;
  /** Texte d'une mesure de Chronomètre ou d'un Délai calculé (2026-11-02),
   * fourni par App.tsx qui connaît le programme envoyé ; null sinon. */
  describe?: (e: LogEvent) => string | null;
  /** Blocs DELAY du programme envoyé, pour le chronogramme (App.tsx). */
  delays?: Map<number, DelayInfo>;
  /** Couleur de repérage par canal (App.tsx), pour le chronogramme. */
  channelColors?: Map<string, string>;
  /** Prises connectées du programme envoyé, pour le chronogramme (2026-11-13). */
  plugs?: Map<number, PlugInfo>;
}

/** Execution log (docs/mockups/block-editor-preview.html's "Journal
 * d'exécution" panel, ported to the real app -- decided 2026-09-17).
 * GET_LOG drains the device's ring buffer, so there can only be one
 * consumer: App.tsx now owns the sonde (same interval as GET_STATUS,
 * also driving the nodes' green "activity" dot) and accumulates events
 * here; "Rafraîchir" just asks it to poll immediately instead of
 * waiting for the next tick.
 *
 * "Vider"/marqueur de démarrage (2026-09-18) : demandé pour distinguer
 * facilement plusieurs séquences lancées à la suite dans un journal qui
 * s'accumule -- "Vider" efface juste l'affichage local (le tampon
 * matériel n'a pas de notion de "session", rien à faire côté firmware).
 * "start" (TF_LOG_START) était déjà présent dans le flux mais rendu
 * comme une ligne d'événement ordinaire ("start · undefined ·
 * undefined", channel/value n'ayant aucun sens pour ce genre -- voir
 * tf_event_log.h) ; affiché ici comme un séparateur visuel distinct. */
export function LogPanel({ initialView, connected, events, onRefresh, onClear, describe, delays, channelColors, plugs }: Props) {
  const [onlyLastRun, setOnlyLastRun] = useState(true);
  /* Vue du journal ou chronogramme de la dernière séquence (2026-11-12). */
  const [view, setView] = useState<"journal" | "chrono">(initialView ?? "journal");
  /* Temps relatif au dernier marqueur "start" qui précède chaque événement
   * (2026-11-06) : le firmware horodate en µs depuis le démarrage de la
   * carte, pas depuis la séquence. Affichage seulement ; la valeur reçue
   * n'est pas modifiée. */
  const rows: { e: LogEvent; rel: number; isStart: boolean }[] = [];
  let base: number | null = null;
  for (const e of events) {
    if (e.kind === "start") base = e.tick;
    rows.push({ e, rel: base === null ? e.tick : e.tick - base, isStart: e.kind === "start" });
  }
  const lastStart = rows.map((r) => r.isStart).lastIndexOf(true);
  const shown = onlyLastRun && lastStart >= 0 ? rows.slice(lastStart) : rows;
  const visible = shown.map((r) => ({ ...r.e, tick: r.rel }));
  return (
    <div className="panel log">
      <div className="log-head">
        <h2>{t("log.title")}</h2>
        <div className="log-actions">
          <input
            type="checkbox"
            checked={onlyLastRun}
            title={t("log.only_last_run")}
            aria-label={t("log.only_last_run")}
            onChange={(e) => setOnlyLastRun(e.target.checked)}
          />
          <button className="tool-btn" onClick={onClear} disabled={events.length === 0}>
            {t("log.clear")}
          </button>
          <button className="tool-btn" onClick={onRefresh} disabled={!connected}>
            {t("log.refresh")}
          </button>
        </div>
      </div>
      <div className="log-views" role="tablist">
        <button className={`tool-btn ${view === "journal" ? "active" : ""}`} role="tab" aria-selected={view === "journal"} onClick={() => setView("journal")}>
          {t("log.view_journal")}
        </button>
        <button className={`tool-btn ${view === "chrono" ? "active" : ""}`} role="tab" aria-selected={view === "chrono"} onClick={() => setView("chrono")}>
          {t("log.view_chrono")}
        </button>
      </div>
      {view === "chrono" ? (
        <div className="log-lines log-lines-chrono">
          <ChronogramPanel events={events} delays={delays} channelColors={channelColors} plugs={plugs} />
        </div>
      ) : (
      <div className="log-lines">
        {visible.length === 0 ? (
          <p className="empty-hint">{t("log.empty")}</p>
        ) : (
          visible.map((e, i) =>
            e.kind === "start" ? (
              <div className="log-run-marker" key={i}>
                <span className="t">{e.tick} µs</span> — {t("log.run_started")}
              </div>
            ) : describe?.(e) ? (
              <div className="log-line mono log-measure" key={i}>
                <span className="t">{e.tick} µs</span>
                <span className="evt">{describe(e)}</span>
              </div>
            ) : (
              <div className="log-line mono" key={i}>
                <span className="t">{e.tick} µs</span>
                <span className="evt">
                  {e.kind} · {e.channel} · {e.value}
                </span>
              </div>
            ),
          )
        )}
      </div>
      )}
    </div>
  );
}
