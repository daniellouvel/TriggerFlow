import { useState } from "react";
import { CATEGORY_ORDER, CATEGORY_COLOR_VAR, CATEGORY_LABEL_KEY, blocksByCategory } from "../model/blocks";
import { t } from "../i18n";
import { BLOCK_ICON } from "../model/blockIcons";

interface Props {
  hiddenBlocks: Set<string>;
  /** Types de bloc déjà présents sur le canevas (2026-09-22) -- sert
   * uniquement à griser les blocs `singleton` (START) une fois qu'un
   * exemplaire existe déjà, pour empêcher au dépôt le piège silencieux
   * "deux Départ, seul le premier compte" plutôt que de laisser
   * l'utilisateur le découvrir après coup. */
  presentTypes: Set<string>;
}

/** Palette de blocs, glissable sur le canevas (docs/06-moteur-de-blocs.md §6.1).
 * Filtrée par les blocs masqués (préférence locale, voir SettingsPanel) et
 * par la recherche texte -- les deux réduisent la liste affichée, aucune
 * des deux ne touche au modèle de données. */
export function Palette({ hiddenBlocks, presentTypes }: Props) {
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
              {items.map((b) => {
                const disabled = b.singleton === true && presentTypes.has(b.typeName);
                return (
                  <div
                    key={b.typeName}
                    className={disabled ? "block-chip block-chip-disabled" : "block-chip"}
                    draggable={!disabled}
                    title={disabled ? t("panel.palette.singleton_placed") : undefined}
                    onDragStart={(e) => {
                      if (disabled) {
                        e.preventDefault();
                        return;
                      }
                      e.dataTransfer.setData("application/tf-block-type", b.typeName);
                      e.dataTransfer.effectAllowed = "move";
                    }}
                  >
                    <span className="block-chip-icon" aria-hidden="true">{BLOCK_ICON[b.typeName] ?? "•"}</span>
                    {t(b.labelKey)}
                  </div>
                );
              })}
            </div>
          </div>
        );
      })}
    </div>
  );
}
