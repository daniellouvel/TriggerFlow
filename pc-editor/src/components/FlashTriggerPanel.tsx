import { useEffect, useState } from "react";
import { t } from "../i18n";
import type { BlockNode } from "../model/graphAdapter";
import {
  NO_FLASH,
  STANDARD_POWERS,
  latencyFor,
  powerFraction,
  type FlashAssignment,
  type FlashProfile,
} from "../model/flashLibrary";

interface Props {
  node: BlockNode;
  library: FlashProfile[];
  /** Affectation enregistrée pour cette sortie dans la table du programme. */
  saved?: FlashAssignment;
  onChange: (nodeId: string, key: string, value: string | number) => void;
  /** Écrit (ou retire, si null) l'affectation de la sortie dans la configuration du programme. */
  onSave: (output: string, assignment: FlashAssignment | null) => void;
  /** Enregistre un retard saisi pour une puissance du flash (2026-11-07). */
  onSaveCalibration: (profileId: string, power: string, latencyUs: number) => void;
}

/** Réglage du Déclencheur flash : quel flash, quelle puissance et quel retard sont
 * branchés sur cette sortie. Un seul bouton « Enregistrer dans la configuration » :
 * il enregistre le choix et le retard saisi, que le Délai calculé lit. Le firmware
 * ne reçoit rien de ce panneau. */
export function FlashTriggerPanel({ node, library, saved, onChange, onSave, onSaveCalibration }: Props) {
  const params = node.data.params;
  const output = String(params.channel ?? "");
  /* Un flash supprimé de la bibliothèque n'existe plus : le bloc revient à « sans configuration ». */
  const storedId = String(params.flashProfile ?? NO_FLASH);
  const profileId = storedId === NO_FLASH || library.some((p) => p.id === storedId) ? storedId : NO_FLASH;
  const power = String(params.flashPower ?? "1/16");

  const profile = library.find((p) => p.id === profileId);
  const latency = profile ? latencyFor(profile, power) : null;
  const currentUs = latency?.latencyUs ?? 0;

  /* Retard : saisie liée au flash, à la puissance et au retard courant. */
  const draftKey = `${profileId}|${power}|${currentUs}`;
  const [usState, setUsState] = useState<{ key: string; value: number }>({ key: draftKey, value: currentUs });
  const draftUs = usState.key === draftKey ? usState.value : currentUs;
  const usValid = Number.isFinite(draftUs) && draftUs >= 0 && powerFraction(power) !== null;

  const timeChanged = profileId !== NO_FLASH && draftUs !== currentUs;
  const choiceChanged =
    profileId !== NO_FLASH &&
    (!saved || saved.profileId !== profileId || saved.power !== power || saved.latencyUs !== draftUs);
  const canSave = profileId !== NO_FLASH && usValid && (timeChanged || choiceChanged);

  /* Le choix du flash et de sa puissance entre dans le programme dès qu'il est
   * fait (2026-11-12) : sans cela, le temps de réponse affiché n'était pas envoyé
   * à la carte tant qu'on n'avait pas cliqué sur le bouton. Le bouton ne sert
   * plus qu'à enregistrer un retard modifié à la main. */
  useEffect(() => {
    if (profileId === NO_FLASH || !profile) return;
    if (saved && saved.profileId === profile.id && saved.power === power && saved.latencyUs === currentUs) return;
    onSave(output, { profileId: profile.id, name: profile.name, power, latencyUs: currentUs, estimated: latency?.estimated ?? false });
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [profileId, power, currentUs, saved?.profileId, saved?.power, saved?.latencyUs]);

  const save = () => {
    if (!profile) return;
    if (timeChanged) onSaveCalibration(profile.id, power, draftUs);
    onSave(output, { profileId: profile.id, name: profile.name, power, latencyUs: draftUs, estimated: false });
  };

  return (
    <div className="panel tuner">
      <h2>
        {t("flash_trigger.title")}
        <span className="mono faint">{output}</span>
      </h2>
      <div className="flash-form">
        <label>
          {t("flash_trigger.flash")}
          <select
            className="select-input"
            value={profileId}
            onChange={(e) => {
              onChange(node.id, "flashProfile", e.target.value);
              /* Un flash avec un temps d'impulsion par défaut règle la durée du bloc (2026-11-15). */
              const prof = library.find((p) => p.id === e.target.value);
              if (prof?.pulseMs) {
                onChange(node.id, "duration", prof.pulseMs);
                onChange(node.id, "unit", "ms");
              }
            }}
          >
            <option value={NO_FLASH}>{t("flash_trigger.none")}</option>
            {library.map((p) => (
              <option key={p.id} value={p.id}>{p.name}</option>
            ))}
          </select>
        </label>
        {profileId !== NO_FLASH && (
          <label>
            {t("flash_trigger.power")}
            {/* Liste complète (pas une liste filtrée par la saisie). « Autre… » garde la saisie libre. */}
            <select
              className="select-input mono"
              value={STANDARD_POWERS.includes(power) ? power : "__other__"}
              onChange={(e) => onChange(node.id, "flashPower", e.target.value === "__other__" ? "" : e.target.value)}
            >
              {STANDARD_POWERS.map((pw) => <option key={pw} value={pw}>{pw}</option>)}
              <option value="__other__">{t("flash.power_other")}</option>
            </select>
            {!STANDARD_POWERS.includes(power) && (
              <input
                className="select-input mono"
                value={power}
                placeholder="1/3"
                onChange={(e) => onChange(node.id, "flashPower", e.target.value)}
              />
            )}
          </label>
        )}
        {profileId !== NO_FLASH && (
          <label>
            {t("flash_trigger.latency_label")}
            <input
              className="num-input mono"
              type="number"
              min={0}
              step="any"
              value={draftUs}
              onChange={(e) => setUsState({ key: draftKey, value: Number(e.target.value) })}
            />
          </label>
        )}
      </div>

      {profileId !== NO_FLASH && draftUs > 5_000_000 && (
        <p className="empty-hint">⚠ {t("flash_trigger.slow_warning", { s: (draftUs / 1_000_000).toFixed(1) })}</p>
      )}

      <p className="mono">
        {profileId === NO_FLASH && t("flash_trigger.no_delay")}
        {profileId !== NO_FLASH && !latency && t("flash_trigger.latency_unknown")}
      </p>

      {profileId === NO_FLASH ? (
        <button className="tool-btn" disabled={!saved} onClick={() => onSave(output, null)}>
          {t("flash_trigger.remove_button")}
        </button>
      ) : (
        <button className="tool-btn" disabled={!canSave} onClick={save}>
          {t("flash_trigger.save_button")}
        </button>
      )}
    </div>
  );
}
