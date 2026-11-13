import { t } from "../i18n";
import { newPlugId, plugAddressOk, type PlugEntry } from "../model/plugLibrary";

interface Props {
  plugs: PlugEntry[];
  onChange: (plugs: PlugEntry[]) => void;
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

/** Fenêtre « Prises connectées » (2026-11-13) : nom et adresse de chaque
 * prise. Les blocs Prise connectée choisissent une prise par son nom ; les
 * adresses restent ici et sont recopiées dans les blocs (voir App.tsx). */
export function PlugPanel({ plugs, onChange, onClose }: Props) {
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
                <button className="tool-btn" onClick={() => onChange(plugs.filter((x) => x.id !== p.id))}>
                  {t("plug.delete")}
                </button>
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
