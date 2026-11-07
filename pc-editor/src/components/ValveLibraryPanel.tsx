import { useRef, useState } from "react";
import { t } from "../i18n";
import { parseValveLibrary, saveValveLibraryFile, type ValveProfile } from "../model/valveLibrary";
import { VALVE_OUTPUTS, assignValve, releaseValve, type ValveTable } from "../model/valveTable";

interface Props {
  library: ValveProfile[];
  onLibraryChange: (lib: ValveProfile[]) => void;
  table: ValveTable;
  onTableChange: (table: ValveTable) => void;
  onClose: () => void;
}

/** Fenêtre « Électrovannes » (2026-11-06), disposée comme la fenêtre Flashs :
 * table des sorties du programme, formulaire de création, liste des modèles,
 * puis import et export de la bibliothèque. */
export function ValveLibraryPanel({ library, onLibraryChange, table, onTableChange, onClose }: Props) {
  const [newName, setNewName] = useState("");
  const [newMs, setNewMs] = useState(20);
  const [newOutput, setNewOutput] = useState(VALVE_OUTPUTS[0] ?? "");
  const newValid = newName.trim().length > 0 && Number.isFinite(newMs) && newMs >= 0;
  const fileRef = useRef<HTMLInputElement>(null);

  /* Modification d'un modèle déjà enregistré : la table et les blocs gardent l'identifiant. */
  const [editingId, setEditingId] = useState<string | null>(null);
  const [draft, setDraft] = useState<{ name: string; openMs: number; output: string }>({ name: "", openMs: 0, output: "" });
  const draftValid = draft.name.trim().length > 0 && Number.isFinite(draft.openMs) && draft.openMs >= 0;

  const add = () => {
    if (!newValid) return;
    const p: ValveProfile = {
      id: `valve-${Date.now().toString(36)}`,
      name: newName.trim(),
      openMs: newMs,
      ...(newOutput ? { output: newOutput } : {}),
    };
    onLibraryChange([...library, p]);
    /* Le modèle prend sa sortie par défaut ; celle qu'il occupait avant est libérée. */
    if (p.output) onTableChange(assignValve(table, p.output, p));
    setNewName("");
  };

  /* Sortie où le modèle est réellement branché dans la table du programme (peut différer de sa sortie par défaut). */
  const placedOn = (p: ValveProfile): string | undefined => Object.keys(table).find((out) => table[out].profileId === p.id);

  const remove = (p: ValveProfile) => onLibraryChange(library.filter((v) => v.id !== p.id));

  const startEdit = (p: ValveProfile) => {
    setEditingId(p.id);
    setDraft({ name: p.name, openMs: p.openMs, output: p.output ?? "" });
  };

  const saveEdit = (p: ValveProfile) => {
    if (!draftValid) return;
    const updated: ValveProfile = {
      id: p.id,
      name: draft.name.trim(),
      openMs: draft.openMs,
      ...(draft.output ? { output: draft.output } : {}),
    };
    onLibraryChange(library.map((v) => (v.id === p.id ? updated : v)));
    /* Nouvelle sortie par défaut : la table suit, et l'ancienne sortie se libère. */
    onTableChange(updated.output ? assignValve(table, updated.output, updated) : releaseValve(table, updated.id));
    setEditingId(null);
  };

  const importLibrary = (file: File) => {
    const reader = new FileReader();
    reader.onload = () => {
      const lib = parseValveLibrary(String(reader.result));
      if (lib) onLibraryChange(lib);
      else window.alert(t("valve.import_failed"));
    };
    reader.readAsText(file);
  };

  return (
    <div className="modal-overlay" onClick={onClose}>
      <div className="modal-panel flash-panel" onClick={(e) => e.stopPropagation()}>
        <div className="modal-head">
          <h2>{t("valve.library_title")}</h2>
          <button className="tool-btn" onClick={onClose}>✕</button>
        </div>

        <div className="flash-scroll">
          <h3>{t("valve.program_title")}</h3>
          <p className="empty-hint">{t("valve.program_hint")}</p>
          <table className="flash-table">
            <thead>
              <tr>
                <th>{t("valve.table_output")}</th>
                <th>{t("valve.table_model")}</th>
                <th>{t("valve.table_open")}</th>
              </tr>
            </thead>
            <tbody>
              {VALVE_OUTPUTS.map((out) => {
                const entry = table[out];
                const current = entry && library.some((v) => v.id === entry.profileId) ? entry.profileId : "";
                return (
                  <tr key={out}>
                    <td className="mono">{out}</td>
                    <td>
                      <select
                        className="select-input"
                        value={current}
                        onChange={(e) => onTableChange(assignValve(table, out, library.find((v) => v.id === e.target.value) ?? null))}
                      >
                        <option value="">{t("valve.none")}</option>
                        {entry && !current && <option value={entry.profileId}>{entry.name}</option>}
                        {library.map((v) => (
                          <option key={v.id} value={v.id}>{v.name}</option>
                        ))}
                      </select>
                    </td>
                    <td className="mono">
                      {entry ? `${entry.openMs} ms` : "—"}
                      {!entry && <span className="pill unknown">{t("valve.unknown_short")}</span>}
                    </td>
                  </tr>
                );
              })}
            </tbody>
          </table>

          <h3>{t("valve.new_title")}</h3>
          <div className="flash-form">
            <label>
              {t("valve.new_name")}
              <input className="select-input" value={newName} onChange={(e) => setNewName(e.target.value)} />
            </label>
            <label>
              {t("valve.new_ms")}
              <input className="num-input mono" type="number" min={0} step="any" value={newMs} onChange={(e) => setNewMs(Number(e.target.value))} />
            </label>
            <label>
              {t("valve.output")}
              <select className="select-input" value={newOutput} onChange={(e) => setNewOutput(e.target.value)}>
                <option value="">{t("valve.output_none")}</option>
                {VALVE_OUTPUTS.map((o) => <option key={o} value={o}>{o}</option>)}
              </select>
            </label>
          </div>
          <button className="tool-btn" disabled={!newValid} onClick={add}>{t("valve.add")}</button>
          {!newValid && <p className="empty-hint">{t("valve.invalid")}</p>}

          <h3>{t("valve.library_list")}</h3>
          {library.length === 0 && <p className="empty-hint">{t("valve.library_empty")}</p>}
          {library.map((p) =>
            editingId === p.id ? (
              <div className="flash-lib-row" key={p.id}>
                <div className="flash-form">
                  <label>
                    {t("valve.new_name")}
                    <input className="select-input" value={draft.name} onChange={(e) => setDraft({ ...draft, name: e.target.value })} />
                  </label>
                  <label>
                    {t("valve.new_ms")}
                    <input
                      className="num-input mono"
                      type="number"
                      min={0}
                      step="any"
                      value={draft.openMs}
                      onChange={(e) => setDraft({ ...draft, openMs: Number(e.target.value) })}
                    />
                  </label>
                  <label>
                    {t("valve.output")}
                    <select className="select-input" value={draft.output} onChange={(e) => setDraft({ ...draft, output: e.target.value })}>
                      <option value="">{t("valve.output_none")}</option>
                      {VALVE_OUTPUTS.map((o) => <option key={o} value={o}>{o}</option>)}
                    </select>
                  </label>
                </div>
                <div className="tuner-actions">
                  <button className="tool-btn" disabled={!draftValid} onClick={() => saveEdit(p)}>{t("valve.save_edit")}</button>
                  <button className="tool-btn" onClick={() => setEditingId(null)}>{t("valve.cancel_edit")}</button>
                </div>
              </div>
            ) : (
              <div className="flash-lib-row" key={p.id}>
                <span className="flash-lib-name">{p.name}</span>
                <span className="mono faint">
                  {p.openMs} ms · {p.output ? t("valve.row_default", { out: p.output }) : t("valve.row_no_default")}
                  {" · "}
                  {placedOn(p) ? t("valve.row_placed", { out: placedOn(p)! }) : t("valve.row_unplaced")}
                </span>
                <div className="tuner-actions">
                  <button className="tool-btn" onClick={() => startEdit(p)}>{t("valve.edit")}</button>
                  <button className="tool-btn" onClick={() => remove(p)}>{t("valve.delete")}</button>
                </div>
              </div>
            ),
          )}
        </div>

        <div className="modal-actions">
          <button className="tool-btn" onClick={() => fileRef.current?.click()}>{t("valve.import")}</button>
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
          <button className="tool-btn" disabled={library.length === 0} onClick={() => saveValveLibraryFile(library)}>
            {t("valve.export")}
          </button>
        </div>
      </div>
    </div>
  );
}
