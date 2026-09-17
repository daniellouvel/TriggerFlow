import { t } from "../i18n";

/** channel/value are absent for "node_exec" (App.tsx's node-highlighting
 * signal, carries node_index instead -- see tf_event_log.h) -- filtered
 * out of this panel's display below, a human reading the journal cares
 * about hardware actions, not every control-flow step. */
export type LogEvent = { tick: number; kind: string; channel?: string; value?: number; node_index?: number };

interface Props {
  connected: boolean;
  events: LogEvent[];
  onRefresh: () => void;
}

/** Execution log (docs/mockups/block-editor-preview.html's "Journal
 * d'exécution" panel, ported to the real app -- decided 2026-09-17).
 * GET_LOG drains the device's ring buffer, so there can only be one
 * consumer: App.tsx now owns the sonde (same interval as GET_STATUS,
 * also driving the nodes' green "activity" dot) and accumulates events
 * here; "Rafraîchir" just asks it to poll immediately instead of
 * waiting for the next tick. */
export function LogPanel({ connected, events, onRefresh }: Props) {
  const visible = events.filter((e) => e.kind !== "node_exec");
  return (
    <div className="log">
      <div className="log-head">
        <h2>{t("log.title")}</h2>
        <button className="tool-btn" onClick={onRefresh} disabled={!connected}>
          {t("log.refresh")}
        </button>
      </div>
      <div className="log-lines">
        {visible.length === 0 ? (
          <p className="empty-hint">{t("log.empty")}</p>
        ) : (
          visible.map((e, i) => (
            <div className="log-line mono" key={i}>
              <span className="t">{e.tick} µs</span>
              <span className="evt">
                {e.kind} · {e.channel} · {e.value}
              </span>
            </div>
          ))
        )}
      </div>
    </div>
  );
}
