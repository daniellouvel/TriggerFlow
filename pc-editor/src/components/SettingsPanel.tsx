import { CATEGORY_ORDER, CATEGORY_COLOR_VAR, CATEGORY_LABEL_KEY, blocksByCategory } from "../model/blocks";
import { t } from "../i18n";

interface Props {
  hidden: Set<string>;
  onToggle: (typeName: string) => void;
  onShowAll: () => void;
  onClose: () => void;
}

/** Modale "Paramètres" -- pour l'instant uniquement la visibilité des
 * blocs dans la palette (préférence locale au navigateur, voir
 * model/blockVisibility.ts), mais conçue comme le point d'entrée pour
 * d'éventuels autres réglages plus tard. */
export function SettingsPanel({ hidden, onToggle, onShowAll, onClose }: Props) {
  return (
    <div className="modal-overlay" onClick={onClose}>
      <div className="modal-panel" onClick={(e) => e.stopPropagation()}>
        <div className="modal-head">
          <h2>{t("settings.title")}</h2>
          <button className="tool-btn" onClick={onClose}>✕</button>
        </div>
        <p className="empty-hint">{t("settings.blocks_hint")}</p>
        <div className="settings-block-list">
          {CATEGORY_ORDER.map((cat) => (
            <div className="settings-cat" key={cat}>
              <div className="cat-head" style={{ color: `var(${CATEGORY_COLOR_VAR[cat]})` }}>
                <span className="cat-swatch" style={{ background: `var(${CATEGORY_COLOR_VAR[cat]})` }} />
                {t(CATEGORY_LABEL_KEY[cat])}
              </div>
              {blocksByCategory(cat).map((b) => (
                <label className="settings-block-row" key={b.typeName}>
                  <input type="checkbox" checked={!hidden.has(b.typeName)} onChange={() => onToggle(b.typeName)} />
                  {t(b.labelKey)}
                </label>
              ))}
            </div>
          ))}
        </div>
        <div className="modal-actions">
          <button className="tool-btn" onClick={onShowAll}>{t("settings.show_all")}</button>
        </div>
      </div>
    </div>
  );
}
