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

/** Fenêtre « Prises connectées » (2026-11-13) : nom, adresse, type et réglages de chaque prise.
 * Les réglages propres au type (voyants, état au démarrage) sont envoyés à la prise par la carte. */
export function PlugPanel({ plugs, onChange, connected, onApply, onClose }: Props) {
  const [messages, setMessages] = useState<Record<string, string>>({});
  const update = (id: string, patch: Partial<PlugEntry>) =>
    onChange(plugs.map((p) => (p.id === id ? { ...p, ...patch } : p)));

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
            const type: PlugType = p.type ?? "shelly_gen1";
            return (
              <div className="flash-lib-row" key={p.id}>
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
                <select className="select-input" value={type} onChange={(e) => update(p.id, { type: e.target.value as PlugType })}>
                  {PLUG_TYPES.map((o) => (
                    <option key={o.value} value={o.value}>{t(o.labelKey)}</option>
                  ))}
                </select>
                {/* Options du type : seules celles que le pilote de ce type sait régler (Shelly Gen1 pour l'instant). */}
                {type === "shelly_gen1" && (
                  <div className="plug-settings">
                    <label className="settings-block-row">
                      <input type="checkbox" checked={p.ledWifiOff === true} onChange={(e) => update(p.id, { ledWifiOff: e.target.checked })} />
                      {t("plug.led_wifi_off")}
                    </label>
                    <label className="settings-block-row">
                      <input type="checkbox" checked={p.ledPowerOff === true} onChange={(e) => update(p.id, { ledPowerOff: e.target.checked })} />
                      {t("plug.led_power_off")}
                    </label>
                    <label>
                      {t("plug.default_state")}
                      <select
                        className="select-input"
                        value={p.defaultState ?? "off"}
                        onChange={(e) => update(p.id, { defaultState: e.target.value as PlugDefaultState })}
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
                    value={p.stopState ?? "none"}
                    onChange={(e) => update(p.id, { stopState: e.target.value as "none" | "on" | "off" })}
                  >
                    <option value="none">{t("plug.stop_none")}</option>
                    <option value="on">{t("plug.stop_on")}</option>
                    <option value="off">{t("plug.stop_off")}</option>
                  </select>
                </label>
                <div className="tuner-actions">
                  <button
                    className="tool-btn"
                    disabled={!connected || !addressValid}
                    title={connected ? "" : t("plug.needs_connection")}
                    onClick={async () => {
                      const error = await onApply(p);
                      setMessages((m) => ({ ...m, [p.id]: error ?? t("plug.applied") }));
                    }}
                  >
                    {t("plug.apply")}
                  </button>
                  <button className="tool-btn" onClick={() => onChange(plugs.filter((x) => x.id !== p.id))}>
                    {t("plug.delete")}
                  </button>
                </div>
                {messages[p.id] && <p className="empty-hint">{messages[p.id]}</p>}
                {!addressValid && <p className="io-error">{t("plug.address_invalid")}</p>}
                {p.name.trim() === "" && <p className="io-error">{t("plug.name_empty")}</p>}
                {p.name.trim() !== "" && plugs.some((q) => q.id !== p.id && q.name.trim() === p.name.trim()) && (
                  <p className="io-error">{t("plug.name_duplicate")}</p>
                )}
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
    </div>
  );
}
