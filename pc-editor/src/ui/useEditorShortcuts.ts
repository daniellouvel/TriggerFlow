import { useEffect, useRef } from "react";

export type EditorShortcutActions = {
  deleteSelected: () => void;
  undo: () => void;
  redo: () => void;
  newProgram: () => void;
  openProgram: () => void;
  save: () => void;
  openSettings: () => void;
  /** F5 : envoyer le programme puis démarrer. */
  sendAndStart: () => void;
  /** Maj+F5 : arrêter la séquence. */
  stop: () => void;
};

/** Raccourcis clavier de l'éditeur. Ignorés quand le focus est dans un champ
 * de saisie. Les actions sont relues à chaque frappe via une ref, donc le
 * listener n'est enregistré qu'une seule fois. */
export function useEditorShortcuts(actions: EditorShortcutActions): void {
  const ref = useRef(actions);
  useEffect(() => {
    ref.current = actions;
  });

  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      /* Avant le filtre des champs de saisie : on règle un délai dans un
       * champ, puis F5 relance sans quitter le champ. */
      if (e.key === "F5" && !e.ctrlKey && !e.metaKey && !e.altKey) {
        e.preventDefault(); /* sinon F5 recharge la page */
        if (e.shiftKey) ref.current.stop();
        else ref.current.sendAndStart();
        return;
      }
      const target = e.target as HTMLElement | null;
      const tag = target?.tagName;
      if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" || target?.isContentEditable) return;

      const a = ref.current;
      if (e.key === "Delete" || e.key === "Backspace") {
        e.preventDefault();
        a.deleteSelected();
        return;
      }
      if (e.ctrlKey || e.metaKey) {
        if (e.key === "z" && !e.shiftKey) {
          e.preventDefault();
          a.undo();
          return;
        }
        if (e.key === "y" || (e.key === "z" && e.shiftKey)) {
          e.preventDefault();
          a.redo();
          return;
        }
      }
      if (!(e.ctrlKey || e.metaKey) || e.altKey) return;
      if (e.key === ",") {
        e.preventDefault();
        a.openSettings();
        return;
      }
      const k = e.key.toLowerCase();
      if (k === "n" && !e.shiftKey) {
        e.preventDefault();
        a.newProgram();
      } else if (k === "o" && !e.shiftKey) {
        e.preventDefault();
        a.openProgram();
      } else if (k === "s" && !e.shiftKey) {
        e.preventDefault();
        a.save();
      }
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, []);
}
