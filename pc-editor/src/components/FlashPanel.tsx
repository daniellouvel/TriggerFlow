import { useRef, useState } from "react";
import { t } from "../i18n";
import { flashTestFrame } from "../protocol/commands";
import { askConfirm } from "../ui/dialog";
import {
  FLASH_OUTPUTS,
  STANDARD_POWERS,
  latencyFor,
  powerFraction,
  summarizeShots,
  withCalibration,
  type FlashAssignment,
  type FlashProfile,
  type FlashTable,
} from "../model/flashLibrary";

type Reply = { ok: boolean; [key: string]: unknown };

/* Valeur de la liste « Puissance » pour une saisie libre (refonte, 2026-11-15). */
const OTHER_POWER = "__other__";

interface Props {
  library: FlashProfile[];
  onLibraryChange: (lib: FlashProfile[]) => void;
  table: FlashTable;
  onTableChange: (table: FlashTable) => void;
  /** Contrôleur connecté et à l'arrêt : l'étalonnage tire de vrais éclairs. */
  idle: boolean;
  sendFrame: (frame: Uint8Array) => Promise<Reply>;
  onClose: () => void;
}

const NEW_PROFILE = "__new__";
const INPUTS = [1, 2, 3, 4, 5, 6];

function sleep(ms: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

/** Fenêtre « Flashs » (2026-11-02) :
 *  - table des flashs du programme : pour chaque sortie, le flash et la
 *    puissance utilisés, et le retard qui en découle (mesuré ou estimé) --
 *    le Délai calculé qui compense une sortie prend ce retard ;
 *  - étalonnage : le boîtier tire une série d'éclairs sur une sortie et
 *    mesure à chaque fois le temps jusqu'au front d'un capteur de lumière
 *    (FLASH_TEST, un éclair par commande, l'éditeur attend la recharge
 *    entre deux) ; le résultat s'enregistre dans la bibliothèque, pour un
 *    flash et une puissance ;
 *  - export/import de la bibliothèque, qui sinon ne vit que dans ce
 *    navigateur. */
export function FlashPanel({ library, onLibraryChange, table, onTableChange, idle, sendFrame, onClose }: Props) {
  const [profileId, setProfileId] = useState<string>(library[0]?.id ?? NEW_PROFILE);
  /* Un seul choix à la fois : série de calibrage, ou retard saisi à la main (refonte, 2026-11-15). */
  const [mode, setMode] = useState<"series" | "manual">("series");
  const [newName, setNewName] = useState("");
  /* Temps d'impulsion par défaut saisi pour un nouveau flash, enregistré avec son premier étalonnage. */
  const [newPulse, setNewPulse] = useState("");
  const [power, setPower] = useState("1/16");
  const [output, setOutput] = useState("Flash 1");
  const [input, setInput] = useState(1);
  const [threshold, setThreshold] = useState(1650);
  const [edge, setEdge] = useState<"rising" | "falling">("rising");
  const [shotCount, setShotCount] = useState(5);
  const [intervalS, setIntervalS] = useState(3);
  const [shots, setShots] = useState<number[]>([]);
  const [manualUs, setManualUs] = useState(300);
  const [running, setRunning] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const cancelRef = useRef(false);
  const fileRef = useRef<HTMLInputElement>(null);

  const profile = library.find((p) => p.id === profileId);

  const assign = (out: string, profId: string, pow: string) => {
    const next = { ...table };
    const prof = library.find((p) => p.id === profId);
    if (!prof) {
      delete next[out];
    } else {
      const lat = latencyFor(prof, pow);
      const entry: FlashAssignment = {
        profileId: prof.id,
        name: prof.name,
        power: pow,
        latencyUs: lat?.latencyUs ?? 0,
        estimated: lat?.estimated ?? true,
      };
      next[out] = entry;
    }
    onTableChange(next);
  };

  const runCalibration = async () => {
    setRunning(true);
    setShots([]);
    setError(null);
    cancelRef.current = false;
    const got: number[] = [];
    for (let i = 0; i < shotCount && !cancelRef.current; i++) {
      if (i > 0) await sleep(intervalS * 1000);
      if (cancelRef.current) break;
      try {
        const reply = await sendFrame(
          flashTestFrame({ output, input, thresholdMv: threshold, edge, pulseUs: 1000, timeoutMs: 100 }),
        );
        if (reply.ok) {
          got.push(Number(reply.latency_us));
          setShots([...got]);
        } else {
          setError(String(reply.error ?? "?"));
          break;
        }
      } catch (err) {
        setError(err instanceof Error ? err.message : String(err));
        break;
      }
    }
    setRunning(false);
  };

  /* Suppression d'un flash de la bibliothèque (2026-11-06). Les sorties du
   * programme qui l'utilisaient perdent leur retard : App.handleLibraryChange
   * retire leur entrée de la table. */
  const deleteProfile = async (p: FlashProfile) => {
    if (!(await askConfirm(t("flash.delete_confirm", { name: p.name })))) return;
    onLibraryChange(library.filter((x) => x.id !== p.id));
    if (profileId === p.id) setProfileId(library.find((x) => x.id !== p.id)?.id ?? NEW_PROFILE);
  };

  /* Un nouveau flash garde le temps d'impulsion saisi à sa création (2026-11-15). */
  const withNewPulse = (lib: FlashProfile[], id: string): FlashProfile[] => {
    const v = Number(newPulse);
    if (profileId !== NEW_PROFILE || !(v > 0)) return lib;
    return lib.map((p) => (p.id === id ? { ...p, pulseMs: v } : p));
  };
  const nameForSave = () => (profileId === NEW_PROFILE ? newName.trim() || t("flash.unnamed") : profile?.name ?? "");

  const saveCalibration = () => {
    if (shots.length === 0) return;
    const { lib, profileId: id } = withCalibration(library, profileId === NEW_PROFILE ? null : profileId, nameForSave(), {
      power,
      ...summarizeShots(shots),
      shots: shots.length,
      date: new Date().toISOString(),
    });
    onLibraryChange(withNewPulse(lib, id));
    setProfileId(id);
    setShots([]);
  };

  /* Retard saisi à la main (2026-11-06) : même bibliothèque, même puissance que
   * la série ci-dessus, mais aucun éclair mesuré. */
  const manualValid = Number.isInteger(manualUs) && manualUs >= 0 && powerFraction(power) !== null;
  const saveManual = () => {
    if (!manualValid) return;
    const { lib, profileId: id } = withCalibration(library, profileId === NEW_PROFILE ? null : profileId, nameForSave(), {
      power,
      latencyUs: manualUs,
      minUs: manualUs,
      maxUs: manualUs,
      shots: 0,
      date: new Date().toISOString(),
      manual: true,
    });
    onLibraryChange(withNewPulse(lib, id));
    setProfileId(id);
  };

  const exportLibrary = () => {
    const blob = new Blob([JSON.stringify(library, null, 2)], { type: "application/json" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = "flashs.tfflash.json";
    a.click();
    URL.revokeObjectURL(url);
  };

  const importLibrary = (file: File) => {
    const reader = new FileReader();
    reader.onload = () => {
      try {
        const data = JSON.parse(String(reader.result));
        if (!Array.isArray(data)) throw new Error("format");
        /* Fusion : un flash importé remplace celui de même identifiant. */
        const byId = new Map(library.map((p) => [p.id, p]));
        for (const p of data as FlashProfile[]) {
          if (p && typeof p.id === "string" && Array.isArray(p.calibrations)) byId.set(p.id, p);
        }
        onLibraryChange([...byId.values()]);
      } catch {
        setError(t("flash.import_failed"));
      }
    };
    reader.readAsText(file);
  };

  const summary = shots.length ? summarizeShots(shots) : null;

  return (
    <div className="modal-overlay" onClick={() => !running && onClose()}>
      <div className="modal-panel flash-panel" onClick={(e) => e.stopPropagation()}>
        <div className="modal-head">
          <h2>{t("flash.title")}</h2>
          <button className="tool-btn" onClick={onClose} disabled={running}>✕</button>
        </div>

        <div className="flash-scroll">
          <h3>{t("flash.table_title")}</h3>
          <p className="empty-hint">{t("flash.table_hint")}</p>
          <table className="flash-table">
            <thead>
              <tr>
                <th>{t("flash.output")}</th>
                <th>{t("flash.flash")}</th>
                <th>{t("flash.power")}</th>
                <th>{t("flash.latency")}</th>
              </tr>
            </thead>
            <tbody>
              {FLASH_OUTPUTS.map((out) => {
                const entry = table[out];
                const prof = entry ? library.find((p) => p.id === entry.profileId) : undefined;
                const powers = prof ? prof.calibrations.map((c) => c.power) : [];
                const choices = entry && !powers.includes(entry.power) ? [...powers, entry.power] : powers;
                return (
                  <tr key={out}>
                    <td className="mono">{out}</td>
                    <td>
                      <select
                        className="select-input"
                        value={entry?.profileId ?? ""}
                        onChange={(e) => {
                          const p = library.find((x) => x.id === e.target.value);
                          assign(out, e.target.value, p?.calibrations[0]?.power ?? "1/1");
                        }}
                      >
                        <option value="">{t("flash.none")}</option>
                        {/* Un flash du programme absent de cette bibliothèque reste affiché. */}
                        {entry && !prof && <option value={entry.profileId}>{entry.name}</option>}
                        {library.map((p) => (
                          <option key={p.id} value={p.id}>{p.name}</option>
                        ))}
                      </select>
                    </td>
                    <td>
                      {entry && (
                        <select
                          className="select-input mono"
                          value={entry.power}
                          disabled={!prof}
                          onChange={(e) => assign(out, entry.profileId, e.target.value)}
                        >
                          {choices.map((pw) => (
                            <option key={pw} value={pw}>{pw}</option>
                          ))}
                          {STANDARD_POWERS.filter((pw) => !choices.includes(pw)).map((pw) => (
                            <option key={pw} value={pw}>{pw} ({t("flash.not_calibrated")})</option>
                          ))}
                        </select>
                      )}
                    </td>
                    <td className="mono">
                      {entry ? `${entry.latencyUs} µs` : "—"}
                      {entry?.estimated && <span className="pill unknown" title={t("flash.estimated_hint")}>{t("flash.estimated")}</span>}
                    </td>
                  </tr>
                );
              })}
            </tbody>
          </table>
          <p className="empty-hint">{t("flash.power_reminder")}</p>

          <h3>{t("flash.calibrate_title")}</h3>
          <p className="empty-hint">{t("flash.calibrate_hint")}</p>
          <div className="seg" role="group" aria-label={t("flash.calibrate_title")}>
            <button className={mode === "series" ? "tool-btn active" : "tool-btn"} aria-pressed={mode === "series"} onClick={() => setMode("series")}>{t("flash.mode_series")}</button>
            <button className={mode === "manual" ? "tool-btn active" : "tool-btn"} aria-pressed={mode === "manual"} onClick={() => setMode("manual")}>{t("flash.mode_manual")}</button>
          </div>
          {/* Une rangée fixe, dans l'ordre du tableau de la bibliothèque : Flash, Nom, Puissance,
           * Impulsion, Retard. Chaque champ garde sa place, quel que soit le mode (2026-11-15). */}
          <div className="flash-form flash-row">
            {/* Flash et nom dans une seule zone : la liste des flashs, ou le nom d'un nouveau flash à sa place. */}
            <label>
              {t("flash.flash")}
              {profileId === NEW_PROFILE ? (
                <span className="flash-merge">
                  <input
                    className="select-input"
                    autoFocus
                    value={newName}
                    placeholder="Godox TT600"
                    onChange={(e) => setNewName(e.target.value)}
                  />
                  {library.length > 0 && (
                    <button className="tool-btn" title={t("flash.back_to_list")} aria-label={t("flash.back_to_list")} onClick={() => setProfileId(library[0].id)}>
                      ↩
                    </button>
                  )}
                </span>
              ) : (
                <select className="select-input" value={profileId} onChange={(e) => setProfileId(e.target.value)}>
                  {library.map((p) => (
                    <option key={p.id} value={p.id}>{p.name}</option>
                  ))}
                  <option value={NEW_PROFILE}>{t("flash.new")}</option>
                </select>
              )}
            </label>
            <label>
              {t("flash.power")}
              {/* Liste complète (pas une liste filtrée par la saisie). « Autre… » garde la saisie libre. */}
              <select
                className="select-input mono"
                value={STANDARD_POWERS.includes(power) ? power : OTHER_POWER}
                onChange={(e) => setPower(e.target.value === OTHER_POWER ? "" : e.target.value)}
              >
                {STANDARD_POWERS.map((pw) => <option key={pw} value={pw}>{pw}</option>)}
                <option value={OTHER_POWER}>{t("flash.power_other")}</option>
              </select>
              {!STANDARD_POWERS.includes(power) && (
                <input className="select-input mono" value={power} placeholder="1/3" onChange={(e) => setPower(e.target.value)} />
              )}
            </label>
            <label>
              {t("flash.pulse_default")}
              <input
                className="num-input mono"
                type="number"
                min={0}
                step="any"
                disabled={!(profileId === NEW_PROFILE || library.some((p) => p.id === profileId))}
                value={profileId === NEW_PROFILE ? newPulse : (library.find((p) => p.id === profileId)?.pulseMs ?? "")}
                onChange={(e) => {
                  if (profileId === NEW_PROFILE) {
                    setNewPulse(e.target.value);
                    return;
                  }
                  const v = Number(e.target.value);
                  onLibraryChange(library.map((p) => (p.id === profileId ? { ...p, pulseMs: v > 0 ? v : undefined } : p)));
                }}
              />
            </label>
            <label>
              {t("flash.col_latency")}
              {mode === "manual" ? (
                <input
                  className="num-input mono"
                  type="number"
                  min={0}
                  step={1}
                  value={manualUs}
                  onChange={(e) => setManualUs(Number(e.target.value))}
                />
              ) : (
                <input className="num-input mono" disabled placeholder={t("flash.by_series")} />
              )}
            </label>
          </div>
          {mode === "series" && (
            <div className="flash-form">
              <label>
                {t("flash.output")}
                <select className="select-input mono" value={output} onChange={(e) => setOutput(e.target.value)}>
                  {FLASH_OUTPUTS.map((o) => <option key={o} value={o}>{o}</option>)}
                </select>
              </label>
              <label>
                {t("flash.sensor_input")}
                <select className="select-input mono" value={input} onChange={(e) => setInput(Number(e.target.value))}>
                  {INPUTS.map((n) => <option key={n} value={n}>Entrée {n}</option>)}
                </select>
              </label>
              <label>
                {t("flash.threshold")}
                <input className="num-input mono" type="number" value={threshold} onChange={(e) => setThreshold(Number(e.target.value))} />
              </label>
              <label>
                {t("field.edge")}
                <select className="select-input" value={edge} onChange={(e) => setEdge(e.target.value as "rising" | "falling")}>
                  <option value="rising">{t("field.edge.rising")}</option>
                  <option value="falling">{t("field.edge.falling")}</option>
                </select>
              </label>
              <label>
                {t("flash.shots")}
                <input className="num-input mono" type="number" min={1} max={20} value={shotCount} onChange={(e) => setShotCount(Math.max(1, Math.min(20, Number(e.target.value))))} />
              </label>
              <label>
                {t("flash.interval")}
                <input className="num-input mono" type="number" min={1} max={30} value={intervalS} onChange={(e) => setIntervalS(Math.max(1, Math.min(30, Number(e.target.value))))} />
              </label>
            </div>
          )}

          {mode === "series" ? (
            <>
              <div className="tuner-actions">
                {running ? (
                  <button className="tool-btn" onClick={() => (cancelRef.current = true)}>{t("flash.cancel")}</button>
                ) : (
                  <button className="tool-btn" disabled={!idle} title={idle ? "" : t("tuner.needs_idle")} onClick={runCalibration}>
                    {t("flash.run")}
                  </button>
                )}
                <button className="tool-btn" disabled={running || shots.length === 0} onClick={saveCalibration}>
                  {t("flash.validate")}
                </button>
              </div>
              {!running && !idle && <p className="empty-hint">{t("tuner.needs_idle")}</p>}
              {!running && shots.length === 0 && <p className="empty-hint">{t("flash.save_needs_shots")}</p>}
              {shots.length > 0 && (
                <p className="mono flash-shots">
                  {shots.map((s) => `${s} µs`).join(" · ")}
                  {summary && ` — ${t("flash.summary", { mean: summary.latencyUs, min: summary.minUs, max: summary.maxUs })}`}
                </p>
              )}
            </>
          ) : (
            <>
              <p className="empty-hint">{t("flash.manual_hint")}</p>
              <div className="tuner-actions">
                <button className="tool-btn" disabled={!manualValid} onClick={saveManual}>
                  {t("flash.validate")}
                </button>
              </div>
              {!manualValid && <p className="empty-hint">{t("flash.manual_invalid")}</p>}
            </>
          )}

          <h3>{t("flash.library_title")}</h3>
          {library.length === 0 && <p className="empty-hint">{t("flash.library_empty")}</p>}
          {library.length > 0 && (
            <table className="flash-lib-table">
              <thead>
                <tr>
                  <th>{t("flash.col_flash")}</th>
                  <th>{t("flash.col_power")}</th>
                  <th>{t("flash.col_pulse")}</th>
                  <th>{t("flash.col_latency")}</th>
                  <th />
                </tr>
              </thead>
              <tbody>
                {library.flatMap((p) => {
                  const pulse = p.pulseMs !== undefined ? String(p.pulseMs) : "—";
                  const del = (
                    <button className="tool-btn" disabled={running} onClick={() => void deleteProfile(p)}>
                      {t("flash.delete")}
                    </button>
                  );
                  if (p.calibrations.length === 0) {
                    return [
                      <tr key={p.id}>
                        <td>{p.name}</td>
                        <td className="faint" colSpan={2}>{t("flash.no_calibration")}</td>
                        <td className="mono">{pulse}</td>
                        <td>{del}</td>
                      </tr>,
                    ];
                  }
                  return p.calibrations.map((c, i) => (
                    <tr key={`${p.id}-${c.power}`}>
                      <td>{i === 0 ? p.name : ""}</td>
                      <td className="mono">{c.power}</td>
                      <td className="mono">{i === 0 ? pulse : ""}</td>
                      <td className="mono">
                        {c.latencyUs} µs{c.manual ? ` (${t("flash.manual_mark")})` : ""}
                      </td>
                      <td>{i === 0 ? del : ""}</td>
                    </tr>
                  ));
                })}
              </tbody>
            </table>
          )}
          {error && <p className="io-error">{error}</p>}
        </div>

        <div className="modal-actions">
          <button className="tool-btn" onClick={() => fileRef.current?.click()}>{t("flash.import")}</button>
          <input
            ref={fileRef}
            type="file"
            accept=".json,application/json"
            style={{ display: "none" }}
            onChange={(e) => {
              if (e.target.files?.[0]) importLibrary(e.target.files[0]);
              e.target.value = "";
            }}
          />
          <button className="tool-btn" disabled={library.length === 0} onClick={exportLibrary}>{t("flash.export")}</button>
          {library.length === 0 && <span className="empty-hint">{t("flash.export_needs_library")}</span>}
        </div>
      </div>
    </div>
  );
}
