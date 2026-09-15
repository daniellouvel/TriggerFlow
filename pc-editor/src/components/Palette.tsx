import { CATEGORY_ORDER, CATEGORY_COLOR_VAR, CATEGORY_LABEL_KEY, blocksByCategory } from "../model/blocks";
import { t } from "../i18n";

/** Palette de blocs, glissable sur le canevas (docs/06-moteur-de-blocs.md §6.1). */
export function Palette() {
  return (
    <div className="palette">
      <h2>{t("panel.palette.title")}</h2>
      {CATEGORY_ORDER.map((cat) => (
        <div className="cat" key={cat}>
          <div className="cat-head" style={{ color: `var(${CATEGORY_COLOR_VAR[cat]})` }}>
            <span className="cat-swatch" style={{ background: `var(${CATEGORY_COLOR_VAR[cat]})` }} />
            {t(CATEGORY_LABEL_KEY[cat])}
          </div>
          <div className="cat-items">
            {blocksByCategory(cat).map((b) => (
              <div
                key={b.typeName}
                className="block-chip"
                draggable
                onDragStart={(e) => {
                  e.dataTransfer.setData("application/tf-block-type", b.typeName);
                  e.dataTransfer.effectAllowed = "move";
                }}
              >
                {t(b.labelKey)}
              </div>
            ))}
          </div>
        </div>
      ))}
    </div>
  );
}
