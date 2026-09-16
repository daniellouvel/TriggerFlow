import { useState } from "react";
import { t } from "../i18n";
import { getLogFrame } from "../protocol/commands";

type Reply = { ok: boolean; [key: string]: unknown };
type LogEvent = { tick: number; kind: string; channel: string; value: number };

interface Props {
  connected: boolean;
  sendFrame: (frame: Uint8Array) => Promise<Reply>;
}

/** Execution log (docs/mockups/block-editor-preview.html's "Journal
 * d'exécution" panel, ported to the real app -- decided 2026-09-17).
 * GET_LOG drains the device's ring buffer on each click; there is no
 * push/streaming variant, so this is pull-only by design (docs/04
 * §4.4's simplification). */
export function LogPanel({ connected, sendFrame }: Props) {
  const [events, setEvents] = useState<LogEvent[]>([]);
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState(false);

  const refresh = async () => {
    setLoading(true);
    try {
      const reply = await sendFrame(getLogFrame());
      if (reply.ok && Array.isArray(reply.events)) {
        setEvents(reply.events as LogEvent[]);
        setError(null);
      } else if (!reply.ok) {
        setError(String(reply.error ?? "?"));
      }
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    } finally {
      setLoading(false);
    }
  };

  return (
    <div className="log">
      <div className="log-head">
        <h2>{t("log.title")}</h2>
        <button className="tool-btn" onClick={refresh} disabled={!connected || loading}>
          {t("log.refresh")}
        </button>
      </div>
      {error && <p className="io-error">{error}</p>}
      <div className="log-lines">
        {events.length === 0 ? (
          <p className="empty-hint">{t("log.empty")}</p>
        ) : (
          events.map((e, i) => (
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
