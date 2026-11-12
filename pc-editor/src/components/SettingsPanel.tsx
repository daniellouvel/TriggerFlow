import { CATEGORY_ORDER, CATEGORY_COLOR_VAR, CATEGORY_LABEL_KEY, blocksByCategory, BLOCKS } from "../model/blocks";
import { configurableFields, type BlockDefaults } from "../model/blockDefaults";
import { t } from "../i18n";

interface Props {
  hidden: Set<string>;
  onToggle: (typeName: string) => void;
  onShowAll: () => void;
  /** Valeurs par défaut des nouveaux blocs (2026-11-12). */
  defaults: BlockDefaults;
  onDefaultChange: (blockType: string, key: string, value: string) => void;
  onDefaultsReset: () => void;
  onClose: () => void;
}

/** Modale "Paramètres" : visibilité des blocs dans la palette, et valeurs par
 * défaut des nouveaux blocs (attente de fin d'impulsion, réglage en prise de
 * vue). Préférences locales au navigateur, voir model/blockVisibility.ts et
 * model/blockDefaults.ts. */
export function SettingsPanel({ hidden, onToggle, onShowAll, defaults, onDefaultChange, onDefaultsReset, onClose }: Props) {
  /* Lignes « bloc / réglage » pour chaque champ configurable, dans l'ordre du catalogue. */
  const defaultRows = BLOCKS.flatMap((block) =>
    configurableFields(block.typeName).map((field) => ({ block, field })),
  );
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

        {defaultRows.length > 0 && (
          <>
            <h2 className="settings-section-title">{t("settings.defaults_title")}</h2>
            <p className="empty-hint">{t("settings.defaults_hint")}</p>
            <div className="settings-block-list">
              {defaultRows.map(({ block, field }) => {
                const builtIn = block.defaultParams[field.key];
                const current = defaults[block.typeName]?.[field.key] ?? String(builtIn ?? "");
                return (
                  <div className="settings-default-row" key={`${block.typeName}.${field.key}`}>
                    <span>
                      {t(block.labelKey)} : {t(field.labelKey)}
                    </span>
                    <select
                      value={current}
                      onChange={(e) => onDefaultChange(block.typeName, field.key, e.target.value)}
                      aria-label={`${t(block.labelKey)} : ${t(field.labelKey)}`}
                    >
                      {(field.options ?? []).map((o) => (
                        <option key={o.value} value={o.value}>
                          {t(o.labelKey)}
                        </option>
                      ))}
                    </select>
                  </div>
                );
              })}
            </div>
            <div className="modal-actions">
              <button className="tool-btn" onClick={onDefaultsReset}>{t("settings.defaults_reset")}</button>
            </div>
          </>
        )}
      </div>
    </div>
  );
}
