import { useEffect, useRef, useState, type ReactNode } from "react";

export interface MenuItem {
  label: string;
  /** Icône affichée à gauche du libellé (ui/icons.tsx). */
  icon?: ReactNode;
  onSelect?: () => void;
  disabled?: boolean;
  /** Raccourci affiché à droite (indication seulement, la touche est gérée ailleurs). */
  shortcut?: string;
  /** Séparateur avant cet élément. */
  separatorBefore?: boolean;
}

export interface MenuGroup {
  label: string;
  items: MenuItem[];
}

interface Props {
  menus: MenuGroup[];
}

/** Barre de menus style application de bureau (2026-11-06) : Fichier,
 * Édition, Configuration, Aide. Un clic ouvre le menu, le survol passe d'un
 * menu à l'autre, un clic ailleurs ou Échap le ferme. */
export function MenuBar({ menus }: Props) {
  const [openIndex, setOpenIndex] = useState<number | null>(null);
  const barRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (openIndex === null) return;
    const onDown = (e: MouseEvent) => {
      if (barRef.current && !barRef.current.contains(e.target as Node)) setOpenIndex(null);
    };
    const onKey = (e: KeyboardEvent) => {
      if (e.key === "Escape") setOpenIndex(null);
    };
    document.addEventListener("mousedown", onDown);
    document.addEventListener("keydown", onKey);
    return () => {
      document.removeEventListener("mousedown", onDown);
      document.removeEventListener("keydown", onKey);
    };
  }, [openIndex]);

  return (
    <div className="menubar" ref={barRef}>
      {menus.map((menu, i) => (
        <div className="menu-wrap" key={menu.label}>
          <button
            type="button"
            className={`menu-title ${openIndex === i ? "open" : ""}`}
            onClick={() => setOpenIndex(openIndex === i ? null : i)}
            onMouseEnter={() => openIndex !== null && setOpenIndex(i)}
          >
            {menu.label}
          </button>
          {openIndex === i && (
            <div className="menu-dropdown" role="menu">
              {menu.items.map((item, j) => (
                <div key={`${item.label}-${j}`}>
                  {item.separatorBefore && <div className="menu-sep" />}
                  <button
                    type="button"
                    role="menuitem"
                    className="menu-item"
                    disabled={item.disabled || !item.onSelect}
                    onClick={() => {
                      setOpenIndex(null);
                      item.onSelect?.();
                    }}
                  >
                    <span className="menu-icon">{item.icon}</span>
                    <span className="menu-label">{item.label}</span>
                    {item.shortcut && <span className="menu-shortcut">{item.shortcut}</span>}
                  </button>
                </div>
              ))}
            </div>
          )}
        </div>
      ))}
    </div>
  );
}
