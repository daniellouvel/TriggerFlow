import { t } from "../i18n";
import type { SessionRecord } from "../model/carnet";

interface Props {
  sessions: SessionRecord[];
  onNoteChange: (id: string, note: string) => void;
  onDelete: (id: string) => void;
  onExport: () => void;
  onClose: () => void;
}

/** Fenêtre du carnet de séance (2026-11-12) : une séance par bloc, avec sa note. */
export function CarnetPanel({ sessions, onNoteChange, onDelete, onExport, onClose }: Props) {
  return (
    <div className="modal-overlay" onClick={onClose}>
      <div className="modal-panel" onClick={(e) => e.stopPropagation()}>
        <div className="modal-head">
          <h2>{t("carnet.title")}</h2>
          <button className="tool-btn" onClick={onClose}>✕</button>
        </div>
        {sessions.length === 0 ? (
          <p className="empty-hint">{t("carnet.empty")}</p>
        ) : (
          <div className="settings-block-list">
            {sessions.map((s) => (
              <div className="carnet-session" key={s.id}>
                <div className="carnet-head">
                  <strong>{new Date(s.date).toLocaleString()}</strong> — {s.program}{" "}
                  <span className="faint">{t("carnet.events_count", { n: s.events.length })}</span>
                </div>
                <textarea
                  className="select-input"
                  rows={2}
                  placeholder={t("carnet.note")}
                  value={s.note}
                  onChange={(e) => onNoteChange(s.id, e.target.value)}
                />
                <button className="tool-btn" onClick={() => onDelete(s.id)}>{t("carnet.delete")}</button>
              </div>
            ))}
          </div>
        )}
        <div className="modal-actions">
          <button className="tool-btn" disabled={sessions.length === 0} onClick={onExport}>{t("carnet.export")}</button>
        </div>
      </div>
    </div>
  );
}
