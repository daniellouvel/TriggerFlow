import { useState } from "react";
import { CATEGORY_ORDER, CATEGORY_COLOR_VAR, CATEGORY_LABEL_KEY, blocksByCategory } from "../model/blocks";
import { t } from "../i18n";

interface Props {
  hiddenBlocks: Set<string>;
}

/** Palette de blocs, glissable sur le canevas (docs/06-moteur-de-blocs.md §6.1).
 * Filtrée par les blocs masqués (préférence locale, voir SettingsPanel) et
 * par la recherche texte -- les deux réduisent la liste affichée, aucune
 * des deux ne touche au modèle de données. */
export function Palette({ hiddenBlocks }: Props) {
  const [query, setQuery] = useState("");
  const normalizedQuery = query.trim().toLowerCase();

  return (
    <div className="palette">
      <h2>{t("panel.palette.title")}</h2>
      <input
        className="palette-search mono"
        type="text"
        placeholder={t("panel.palette.search_placeholder")}
        value={query}
        onChange={(e) => setQuery(e.target.value)}
      />
      {CATEGORY_ORDER.map((cat) => {
        const items = blocksByCategory(cat).filter(
          (b) => !hiddenBlocks.has(b.typeName) && (normalizedQuery === "" || t(b.labelKey).toLowerCase().includes(normalizedQuery)),
        );
        if (items.length === 0) return null;
        return (
          <div className="cat" key={cat}>
            <div className="cat-head" style={{ color: `var(${CATEGORY_COLOR_VAR[cat]})` }}>
              <span className="cat-swatch" style={{ background: `var(${CATEGORY_COLOR_VAR[cat]})` }} />
              {t(CATEGORY_LABEL_KEY[cat])}
            </div>
            <div className="cat-items">
              {items.map((b) => (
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
        );
      })}
    </div>
  );
}
