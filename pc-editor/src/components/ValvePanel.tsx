import { useEffect, useState } from "react";
import { t } from "../i18n";
import type { BlockNode } from "../model/graphAdapter";
import { NO_VALVE, type ValveProfile } from "../model/valveLibrary";
import type { ValveTable } from "../model/valveTable";

interface Props {
  node: BlockNode;
  library: ValveProfile[];
  table: ValveTable;
  /** Choix en cours sur ce bloc, sous la forme « sortie|modèle » (champ valveDraft). */
  draft: string;
  onDraftChange: (value: string) => void;
  /** Enregistre dans la table du programme le modèle choisi pour la sortie de ce bloc
   * (null = la sortie n'a plus de modèle). Le modèle quitte son ancienne sortie. */
  onAssign: (output: string, profile: ValveProfile | null) => void;
  /** Enregistre le temps de réponse du modèle ; la table du programme suit (2026-11-07). */
  onSetModelOpenMs: (modelId: string, openMs: number) => void;
}

/** Réglage d'une électrovanne (2026-11-06), même principe que le Déclencheur flash :
 * le choix fait sur le bloc n'entre dans la table du programme qu'au bouton
 * « Enregistrer dans la configuration ». Sans choix enregistré, le bloc propose le
 * modèle dont cette sortie est la sortie par défaut. */
/** Millisecondes avec au plus 3 décimales, virgule française. */
function fmtMs(ms: number): string {
  return String(Math.round(ms * 1000) / 1000).replace(".", ",");
}

export function ValvePanel({ node, library, table, draft, onDraftChange, onAssign, onSetModelOpenMs }: Props) {
  const output = String(node.data.params.channel ?? "");
  const entry = table[output];

  /* Modèle enregistré pour cette sortie. */
  const savedId = entry && library.some((v) => v.id === entry.profileId) ? entry.profileId : NO_VALVE;
  /* Modèle par défaut de cette sortie, seulement s'il n'est pas branché ailleurs. */
  const placed = (id: string) => Object.values(table).some((e) => e.profileId === id);
  const defaultId = library.find((v) => v.output === output && !placed(v.id))?.id ?? NO_VALVE;
  /* Choix en cours : valable seulement pour la sortie où il a été fait. */
  const draftId = draft.startsWith(`${output}|`)
    ? draft.slice(output.length + 1)
    : savedId !== NO_VALVE
      ? savedId
      : defaultId;
  const draftModel = library.find((v) => v.id === draftId) ?? null;

  /* Temps de réponse : celui du modèle choisi (il suit le choix, et se modifie ici). */
  const currentMs = draftModel?.openMs ?? 0;
  const draftKey = `${draftModel?.id ?? ""}:${currentMs}`;
  const [msState, setMsState] = useState<{ key: string; value: number }>({ key: draftKey, value: currentMs });
  const draftMs = msState.key === draftKey ? msState.value : currentMs;
  const msValid = Number.isFinite(draftMs) && draftMs >= 0;
  const timeChanged = !!draftModel && draftMs !== currentMs;
  const modelChanged = draftId !== savedId;
  const canSave = (modelChanged || timeChanged) && (!draftModel || msValid);

  /* Durée d'impulsion saisie sur le bloc, en ms (null hors mode impulsion). */
  const params = node.data.params;
  const unitFactor: Record<string, number> = { us: 0.001, ms: 1, s: 1000 };
  const pulseMs =
    params.state === "pulse" && typeof params.duration === "number"
      ? params.duration * (unitFactor[String(params.unit ?? "ms")] ?? 1)
      : null;

  /* Le modèle affiché entre dans le programme dès qu'il est choisi (2026-11-12) :
   * sans cela, le temps de réponse n'était pas envoyé à la carte tant qu'on
   * n'avait pas cliqué sur le bouton. Le bouton ne sert plus qu'à retirer le
   * modèle, ou à enregistrer un temps modifié à la main. */
  useEffect(() => {
    if (!draftModel) return;
    if (entry && entry.profileId === draftModel.id && entry.openMs === currentMs) return;
    onAssign(output, { ...draftModel, openMs: currentMs });
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [draftModel?.id, currentMs, entry?.profileId, entry?.openMs, output]);

  return (
    <div className="panel tuner">
      <h2>
        {t("valve.title")}
        <span className="mono faint">{output}</span>
      </h2>
      <div className="flash-form">
        <label>
          {t("valve.model")}
          <select
            className="select-input"
            value={draftModel ? draftModel.id : NO_VALVE}
            onChange={(e) => onDraftChange(`${output}|${e.target.value}`)}
          >
            <option value={NO_VALVE}>{t("valve.none")}</option>
            {library.map((v) => (
              <option key={v.id} value={v.id}>{v.name}</option>
            ))}
          </select>
        </label>
        <label>
          {t("valve.open_label")}
          <input
            className="num-input mono"
            type="number"
            min={0}
            step="any"
            value={draftMs}
            disabled={!draftModel}
            onChange={(e) => setMsState({ key: draftKey, value: Number(e.target.value) })}
          />
        </label>
      </div>
      {/* Un seul bouton : le modèle choisi et son temps de réponse vont dans la configuration (2026-11-07). */}
      <button
        className="tool-btn"
        disabled={!canSave}
        onClick={() => {
          if (draftModel && timeChanged) onSetModelOpenMs(draftModel.id, draftMs);
          onAssign(output, draftModel ? { ...draftModel, openMs: draftMs } : null);
        }}
      >
        {t("valve.save_model")}
      </button>
      {/* Impulsion (2026-12-03) : la carte avance la commande du temps de réponse ET l'allonge
       * d'autant (block_registry.c, exec_digital_output). La vanne reste ouverte la durée saisie. */}
      {pulseMs !== null && draftModel && msValid && draftMs > 0 && (
        <p className="empty-hint">
          {t("valve.pulse_command", { total: fmtMs(pulseMs + draftMs), d: fmtMs(pulseMs), o: fmtMs(draftMs), open: fmtMs(pulseMs) })}
        </p>
      )}
      {!draftModel && <p className="empty-hint">{t("valve.unknown")}</p>}
      {draftModel && draftMs > 5000 && <p className="empty-hint">⚠ {t("valve.slow_warning", { s: (draftMs / 1000).toFixed(1) })}</p>}
      {!entry && defaultId !== NO_VALVE && <p className="empty-hint">{t("valve.default_hint")}</p>}
      <p className="empty-hint">{t("valve.go_config")}</p>
    </div>
  );
}
