import { useState } from "react";
import { t } from "../i18n";
import { PLUG_TYPES, newPlugId, plugAddressOk, type PlugDefaultState, type PlugEntry, type PlugType } from "../model/plugLibrary";

interface Props {
  plugs: PlugEntry[];
  onChange: (plugs: PlugEntry[]) => void;
  /** Contrôleur connecté : seul cas où « Appliquer à la prise » peut envoyer quelque chose. */
  connected: boolean;
  /** Envoie les réglages de cette prise à la carte. Renvoie un message d'erreur, ou null si la prise a répondu. */
  onApply: (plug: PlugEntry) => Promise<string | null>;
  onClose: () => void;
}

/** Premier numéro libre pour « Prise N » : deux prises ne doivent jamais porter le même nom
 * (sinon un renommage ne sait plus quels blocs suivre, 2026-11-13). */
function freeNumber(plugs: PlugEntry[]): number {
  const used = new Set(plugs.map((p) => p.name.trim()));
  let n = 1;
  while (used.has(t("plug.default_name", { n }))) n++;
  return n;
}

/** Fenêtre « Prises connectées » (2026-11-13) : la liste des prises, avec le nom et l'adresse.
 * Les réglages d'une prise (type, voyants, état au démarrage, état au STOP) s'ouvrent dans
 * sa propre fenêtre, par le bouton « Configurer ». */
export function PlugPanel({ plugs, onChange, connected, onApply, onClose }: Props) {
  const [editingId, setEditingId] = useState<string | null>(null);
  const update = (id: string, patch: Partial<PlugEntry>) =>
    onChange(plugs.map((p) => (p.id === id ? { ...p, ...patch } : p)));
  const editing = plugs.find((p) => p.id === editingId) ?? null;

  return (
    <div className="modal-overlay" onClick={onClose}>
      <div className="modal-panel flash-panel" onClick={(e) => e.stopPropagation()}>
        <div className="modal-head">
          <h2>{t("plug.title")}</h2>
          <button className="tool-btn" onClick={onClose}>✕</button>
        </div>
        <div className="flash-scroll">
          <p className="empty-hint">{t("plug.hint")}</p>
          {plugs.length === 0 && <p className="empty-hint">{t("plug.empty")}</p>}
          {plugs.map((p) => {
            const addressValid = plugAddressOk(p.address);
            const duplicate = p.name.trim() !== "" && plugs.some((q) => q.id !== p.id && q.name.trim() === p.name.trim());
            return (
              <div className="plug-row" key={p.id}>
                <div className="plug-row-main">
                  <input
                    className="select-input"
                    value={p.name}
                    placeholder={t("plug.name_placeholder")}
                    aria-label={t("plug.name")}
                    onChange={(e) => update(p.id, { name: e.target.value })}
                  />
                  <input
                    className="select-input mono"
                    value={p.address}
                    placeholder="192.168.4.50"
                    aria-label={t("plug.address")}
                    aria-invalid={!addressValid}
                    onChange={(e) => update(p.id, { address: e.target.value.trim() })}
                  />
                  <button className="tool-btn" onClick={() => setEditingId(p.id)}>{t("plug.configure")}</button>
                  <button className="tool-btn" onClick={() => onChange(plugs.filter((x) => x.id !== p.id))}>
                    {t("plug.delete")}
                  </button>
                </div>
                {!addressValid && <p className="io-error">{t("plug.address_invalid")}</p>}
                {p.name.trim() === "" && <p className="io-error">{t("plug.name_empty")}</p>}
                {duplicate && <p className="io-error">{t("plug.name_duplicate")}</p>}
              </div>
            );
          })}
        </div>
        <div className="modal-actions">
          <button
            className="tool-btn"
            onClick={() => onChange([...plugs, { id: newPlugId(), name: t("plug.default_name", { n: freeNumber(plugs) }), address: "" }])}
          >
            {t("plug.add")}
          </button>
          <button className="tool-btn" onClick={onClose}>{t("plug.ok")}</button>
        </div>
      </div>
      {editing && (
        <PlugConfig
          plug={editing}
          connected={connected}
          onChange={(patch) => update(editing.id, patch)}
          onApply={() => onApply(editing)}
          onClose={() => setEditingId(null)}
        />
      )}
    </div>
  );
}

interface ConfigProps {
  plug: PlugEntry;
  connected: boolean;
  onChange: (patch: Partial<PlugEntry>) => void;
  onApply: () => Promise<string | null>;
  onClose: () => void;
}

/** Configuration d'une prise (2026-11-13) : type, réglages propres au type, état au STOP,
 * et « Appliquer à la prise ». Ouverte depuis la liste, pour ne pas la charger. */
function PlugConfig({ plug, connected, onChange, onApply, onClose }: ConfigProps) {
  const [message, setMessage] = useState<string | null>(null);
  const type: PlugType = plug.type ?? "shelly_gen1";
  const addressValid = plugAddressOk(plug.address);
  return (
    <div className="modal-overlay" onClick={onClose}>
      <div className="modal-panel plug-config-panel" onClick={(e) => e.stopPropagation()}>
        <div className="modal-head">
          <h2>{t("plug.config_title", { name: plug.name || "?" })}</h2>
          <button className="tool-btn" onClick={onClose}>✕</button>
        </div>
        <div className="flash-scroll">
          <label>
            {t("plug.type")}
            <select className="select-input" value={type} onChange={(e) => onChange({ type: e.target.value as PlugType })}>
              {PLUG_TYPES.map((o) => (
                <option key={o.value} value={o.value}>{t(o.labelKey)}</option>
              ))}
            </select>
          </label>
          {/* Options du type : seules celles que le pilote de ce type sait régler (Shelly Gen1 pour l'instant). */}
          {type === "shelly_gen1" && (
            <div className="plug-settings">
              <label className="settings-block-row">
                <input type="checkbox" checked={plug.ledWifiOff === true} onChange={(e) => onChange({ ledWifiOff: e.target.checked })} />
                {t("plug.led_wifi_off")}
              </label>
              <label className="settings-block-row">
                <input type="checkbox" checked={plug.ledPowerOff === true} onChange={(e) => onChange({ ledPowerOff: e.target.checked })} />
                {t("plug.led_power_off")}
              </label>
              <label>
                {t("plug.default_state")}
                <select
                  className="select-input"
                  value={plug.defaultState ?? "off"}
                  onChange={(e) => onChange({ defaultState: e.target.value as PlugDefaultState })}
                >
                  <option value="off">{t("plug.default_state.off")}</option>
                  <option value="on">{t("plug.default_state.on")}</option>
                  <option value="last">{t("plug.default_state.last")}</option>
                </select>
              </label>
            </div>
          )}
          <label>
            {t("plug.stop_state")}
            <select
              className="select-input"
              value={plug.stopState ?? "none"}
              onChange={(e) => onChange({ stopState: e.target.value as "none" | "on" | "off" })}
            >
              <option value="none">{t("plug.stop_none")}</option>
              <option value="on">{t("plug.stop_on")}</option>
              <option value="off">{t("plug.stop_off")}</option>
            </select>
          </label>
          {message && <p className="empty-hint">{message}</p>}
        </div>
        <div className="modal-actions">
          <button
            className="tool-btn"
            disabled={!connected || !addressValid}
            title={connected ? "" : t("plug.needs_connection")}
            onClick={async () => setMessage((await onApply()) ?? t("plug.applied"))}
          >
            {t("plug.apply")}
          </button>
          <button className="tool-btn" onClick={onClose}>{t("plug.ok")}</button>
        </div>
      </div>
    </div>
  );
}
