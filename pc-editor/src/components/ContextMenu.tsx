import { t } from "../i18n";

interface Props {
  x: number;
  y: number;
  onDuplicate: () => void;
  onAddBranch?: () => void;
  onDelete: () => void;
  onClose: () => void;
}

/** Menu contextuel clic-droit sur un bloc (docs/06-moteur-de-blocs.md §6.1 :
 * duplication/suppression doivent être accessibles, pas seulement via le
 * clavier). */
export function ContextMenu({ x, y, onDuplicate, onAddBranch, onDelete, onClose }: Props) {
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
      <div className="context-menu" style={{ left: x, top: y }}>
        <button
          onClick={() => {
            onDuplicate();
            onClose();
          }}
        >
          {t("action.duplicate")}
        </button>
        {onAddBranch && (
          <button
            onClick={() => {
              onAddBranch();
              onClose();
            }}
          >
            {t("action.add_branch")}
          </button>
        )}
        <div className="context-menu-sep" />
        <button
          className="danger"
          onClick={() => {
            onDelete();
            onClose();
          }}
        >
          {t("action.delete")}
        </button>
      </div>
    </>
  );
}
