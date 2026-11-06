import { useEffect, useState } from "react";
import { closeDialog, currentDialog, subscribeDialogs, type DialogRequest } from "../ui/dialog";
import { t } from "../i18n";

/** Rendu des boîtes de dialogue (ui/dialog.ts), avec le logo TriggerFlow. */
export function AppDialogHost() {
  const [dialog, setDialog] = useState<DialogRequest | null>(currentDialog());

  useEffect(() => {
    return subscribeDialogs(() => setDialog(currentDialog()));
  }, []);

  useEffect(() => {
    if (!dialog) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === "Enter") closeDialog(true);
      if (e.key === "Escape") closeDialog(false);
    };
    document.addEventListener("keydown", onKey);
    return () => document.removeEventListener("keydown", onKey);
  }, [dialog]);

  if (!dialog) return null;
  return (
    <div className="app-dialog-overlay" role="dialog" aria-modal="true">
      <div className="app-dialog">
        <img src="/logo.png" alt="TriggerFlow" className="app-dialog-logo" />
        <p className="app-dialog-msg">{dialog.message}</p>
        <div className="app-dialog-actions">
          {dialog.withCancel && (
            <button type="button" className="tool-btn" onClick={() => closeDialog(false)}>
              {t("dialog.cancel")}
            </button>
          )}
          <button type="button" className="tool-btn app-dialog-ok" autoFocus onClick={() => closeDialog(true)}>
            {t("dialog.ok")}
          </button>
        </div>
      </div>
    </div>
  );
}
