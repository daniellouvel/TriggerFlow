import { t } from "../i18n";
import type { BlockNode } from "../model/graphAdapter";
import {
  NO_FLASH,
  STANDARD_POWERS,
  assignmentFor,
  latencyFor,
  type FlashAssignment,
  type FlashProfile,
} from "../model/flashLibrary";

interface Props {
  node: BlockNode;
  library: FlashProfile[];
  onChange: (nodeId: string, key: string, value: string | number) => void;
  /** Écrit (ou retire, si null) l'affectation de la sortie dans la configuration du programme. */
  onSave: (output: string, assignment: FlashAssignment | null) => void;
}

/** Réglage du Déclencheur flash : quel flash et quelle puissance sont branchés
 * sur cette sortie, avec leur retard. Le bouton recopie le choix dans la
 * configuration du programme (table des flashs), que le Délai calculé lit.
 * Le firmware ne reçoit rien de ce panneau. */
export function FlashTriggerPanel({ node, library, onChange, onSave }: Props) {
  const params = node.data.params;
  const output = String(params.channel ?? "");
  /* Un flash supprimé de la bibliothèque n'existe plus : le bloc revient à « sans configuration ». */
  const storedId = String(params.flashProfile ?? NO_FLASH);
  const profileId = storedId === NO_FLASH || library.some((p) => p.id === storedId) ? storedId : NO_FLASH;
  const power = String(params.flashPower ?? "1/16");

  const profile = library.find((p) => p.id === profileId);
  const assignment = profileId === NO_FLASH ? null : assignmentFor(library, profileId, power);
  const latency = profile ? latencyFor(profile, power) : null;

  return (
    <div className="panel tuner">
      <h2>
        {t("flash_trigger.title")}
        <span className="mono faint">{output}</span>
      </h2>
      <div className="flash-form">
        <label>
          {t("flash_trigger.flash")}
          <select className="select-input" value={profileId} onChange={(e) => onChange(node.id, "flashProfile", e.target.value)}>
            <option value={NO_FLASH}>{t("flash_trigger.none")}</option>
            {library.map((p) => (
              <option key={p.id} value={p.id}>{p.name}</option>
            ))}
          </select>
        </label>
        {profileId !== NO_FLASH && (
          <label>
            {t("flash_trigger.power")}
            <input
              className="select-input mono"
              list="flash-trigger-powers"
              value={power}
              onChange={(e) => onChange(node.id, "flashPower", e.target.value)}
            />
            <datalist id="flash-trigger-powers">
              {STANDARD_POWERS.map((pw) => <option key={pw} value={pw} />)}
            </datalist>
          </label>
        )}
      </div>

      <p className="mono">
        {profileId === NO_FLASH && t("flash_trigger.no_delay")}
        {profileId !== NO_FLASH && latency && t("flash_trigger.latency", {
          us: latency.latencyUs,
          kind: latency.estimated ? t("flash_trigger.estimated") : t("flash_trigger.measured"),
        })}
        {profileId !== NO_FLASH && !latency && t("flash_trigger.latency_unknown")}
      </p>

      {profileId === NO_FLASH ? (
        <button className="tool-btn" onClick={() => onSave(output, null)}>
          {t("flash_trigger.remove_button")}
        </button>
      ) : (
        <button className="tool-btn" disabled={!assignment} onClick={() => onSave(output, assignment)}>
          {t("flash_trigger.save_button")}
        </button>
      )}
    </div>
  );
}
