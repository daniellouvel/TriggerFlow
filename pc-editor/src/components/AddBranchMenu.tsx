import { BLOCKS, CATEGORY_LABEL_KEY, CATEGORY_ORDER } from "../model/blocks";
import { t } from "../i18n";

interface Props {
  x: number;
  y: number;
  onPick: (blockType: string) => void;
  onClose: () => void;
}

/** Menu de choix du bloc à ajouter sur une sortie (clic droit sur le "+",
 * 2026-11-06). START n'a pas d'entrée : il ne peut pas suivre une sortie. */
export function AddBranchMenu({ x, y, onPick, onClose }: Props) {
  const pickable = BLOCKS.filter((b) => b.ins > 0);
  return (
    <>
      <div
        className="context-menu-overlay"
        onClick={onClose}
        onContextMenu={(e) => {
          e.preventDefault();
          onClose();
        }}
      />
      <div className="context-menu add-branch-menu" style={{ left: x, top: y }}>
        {CATEGORY_ORDER.map((cat) => {
          const items = pickable.filter((b) => b.category === cat);
          if (items.length === 0) return null;
          return (
            <div key={cat}>
              <div className="add-branch-cat">{t(CATEGORY_LABEL_KEY[cat])}</div>
              {items.map((b) => (
                <button
                  key={b.typeName}
                  onClick={() => {
                    onPick(b.typeName);
                    onClose();
                  }}
                >
                  {t(b.labelKey)}
                </button>
              ))}
            </div>
          );
        })}
      </div>
    </>
  );
}
