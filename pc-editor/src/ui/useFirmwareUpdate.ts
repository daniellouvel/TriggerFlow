import { useState, type RefObject } from "react";
import { t } from "../i18n";
import { checkFirmwareImage, runFirmwareUpdate } from "../protocol/firmwareUpdate";
import { stopFrame } from "../protocol/commands";
import type { SerialTransport } from "../protocol/serialTransport";
import { askConfirm, showMessage } from "./dialog";

/** Mise à jour du firmware par USB (2026-11-06, docs/04 §4.8). Possède
 * l'état d'avancement et l'élément <input type="file"> caché. */
export function useFirmwareUpdate(opts: {
  transportRef: RefObject<SerialTransport | null>;
  /** Ref du <input type="file"> caché, créée par App (voir fileInputRef). */
  inputRef: RefObject<HTMLInputElement | null>;
  connected: boolean;
  /** Appelé après la mise à jour : la carte redémarre, la liaison est morte. */
  onDisconnected: () => void;
}) {
  const [progress, setProgress] = useState<number | null>(null);

  /* Bouton du menu Configuration : ouvre le sélecteur de fichier, ou avertit
   * si la carte n'est pas connectée. */
  const requestUpdate = () => {
    if (!opts.connected) {
      void showMessage(t("firmware.need_connection"));
      return;
    }
    opts.inputRef.current?.click();
  };

  const handleFile = async (file: File) => {
    const transport = opts.transportRef.current;
    if (!transport?.connected) return;
    const image = new Uint8Array(await file.arrayBuffer());
    const problem = checkFirmwareImage(image);
    if (problem) {
      await showMessage(t("firmware.invalid", { problem }));
      return;
    }
    if (!(await askConfirm(t("firmware.confirm", { name: file.name, size: image.length })))) return;
    /* Arrêt forcé avant l'écriture : la carte refuse la mise à jour pendant
     * une séquence (« sequence active »). */
    const stop = await transport.sendFrame(stopFrame());
    if (!stop.ok) {
      await showMessage(t("firmware.failed", { error: String(stop.error ?? "ARRÊT refusé") }));
      return;
    }
    setProgress(0);
    try {
      await runFirmwareUpdate(
        image,
        /* 30 s par trame (2026-11-13) : l'effacement de la partition de destination au début
         * de la mise à jour dépasse les 3 s par défaut pour une image de près de 1 Mo. */
        (frame) => transport.sendFrame(frame, 30000),
        (done, total) => setProgress(Math.round((done * 100) / total)),
      );
      /* La carte redémarre : le port USB disparaît, l'ancienne liaison n'est
       * plus valable. On la ferme proprement et on repart en déconnecté. */
      await transport.disconnect();
      opts.onDisconnected();
      await showMessage(t("firmware.done"));
    } catch (err) {
      await showMessage(t("firmware.failed", { error: err instanceof Error ? err.message : String(err) }));
    } finally {
      setProgress(null);
    }
  };

  return {
    progress,
    requestUpdate,
    handleFile,
  };
}
