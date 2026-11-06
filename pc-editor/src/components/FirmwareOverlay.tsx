import { t } from "../i18n";
import { ProgressRing } from "./ProgressRing";

/** Fenêtre modale d'avancement de la mise à jour firmware (2026-11-06). */
export function FirmwareOverlay({ percent }: { percent: number }) {
  return (
    <div className="firmware-overlay" role="dialog" aria-modal="true" aria-label={t("firmware.button")}>
      <div className="firmware-dialog">
        <div className="firmware-ring-wrap">
          <ProgressRing percent={percent} size={160} />
          <span className="firmware-ring-pct">{percent} %</span>
        </div>
        <p>{t("firmware.wait")}</p>
      </div>
    </div>
  );
}
