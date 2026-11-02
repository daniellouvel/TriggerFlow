import { useEffect, useState } from "react";
import { t } from "../i18n";
import { setTrimFrame } from "../protocol/commands";
import type { BlockNode } from "../model/graphAdapter";
import type { FlashTable } from "../model/flashLibrary";
import { pendingTrim, type KeepTarget, type TrimTable } from "../model/trims";

type Reply = { ok: boolean; [key: string]: unknown };


interface Props {
  nodes: BlockNode[];
  trims: TrimTable;
  onTrimsChange: (next: TrimTable) => void;
  /** Position du bloc dans le programme envoyé, -1 s'il n'y est pas. */
  nodeIndex: (nodeId: string) => number;
  /** Le contrôleur exécute exactement le programme du canevas. */
  synced: boolean;
  connected: boolean;
  sendFrame: (frame: Uint8Array) => Promise<Reply>;
  flashTable: FlashTable;
  onKeep: (nodeId: string, target: KeepTarget, amountUs: number) => void;
}

const STEPS = [1, 10, 100];

function isTrimmable(n: BlockNode): boolean {
  return n.data.blockType === "DELAY_CALC" || (n.data.blockType === "DELAY" && n.data.params.live === "on");
}

/** Panneau « Prise de vue » (2026-11-02) : chaque Délai calculé, et chaque
 * Délai marqué « réglable en prise de vue », s'avance ou se recule en
 * direct (SET_TRIM, pris en compte au déclenchement suivant, même pendant
 * une séquence en boucle), sans renvoyer le programme. Flèches ← et →
 * sur la ligne choisie quand le canevas n'a pas le focus d'un champ.
 * « Garder » reporte la correction dans le programme (durée du délai,
 * correction du Délai calculé) ou, pour la part qui vient d'un flash, dans
 * la bibliothèque ; sinon elle disparaît au prochain envoi. */
export function ShootingPanel({ nodes, trims, onTrimsChange, nodeIndex, synced, connected, sendFrame, flashTable, onKeep }: Props) {
  const rows = nodes.filter(isTrimmable);
  const [step, setStep] = useState(10);
  const [selected, setSelected] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);

  const active = selected && rows.some((r) => r.id === selected) ? selected : rows[0]?.id ?? null;
  const usable = connected && synced;

  const nudge = async (nodeId: string, delta: number) => {
    const index = nodeIndex(nodeId);
    if (index < 0) return;
    const current = trims[nodeId] ?? { trim: 0, kept: 0 };
    const next = current.trim + delta;
    try {
      const reply = await sendFrame(setTrimFrame(index, next));
      if (reply.ok) {
        onTrimsChange({ ...trims, [nodeId]: { ...current, trim: Number(reply.trim_us) } });
        setError(null);
      } else {
        setError(String(reply.error ?? "?"));
      }
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    }
  };

  const undo = async (nodeId: string) => {
    const current = trims[nodeId];
    if (!current) return;
    /* Revient à ce qui a déjà été gardé, pas forcément à zéro. */
    await nudge(nodeId, current.kept - current.trim);
  };

  useEffect(() => {
    if (!usable || !active) return;
    const onKey = (e: KeyboardEvent) => {
      const target = e.target as HTMLElement | null;
      if (target && (target.tagName === "INPUT" || target.tagName === "SELECT" || target.tagName === "TEXTAREA")) return;
      if (e.key === "ArrowLeft") {
        e.preventDefault();
        nudge(active, -step);
      } else if (e.key === "ArrowRight") {
        e.preventDefault();
        nudge(active, step);
      }
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  });

  if (rows.length === 0) return null;

  return (
    <div className="panel shooting">
      <h2>{t("shoot.title")}</h2>
      {!connected && <p className="empty-hint">{t("shoot.needs_connection")}</p>}
      {connected && !synced && <p className="empty-hint">{t("shoot.needs_send")}</p>}

      <div className="tuner-actions">
        <span className="faint">{t("shoot.step")}</span>
        {STEPS.map((s) => (
          <div key={s} className={`unit-opt ${step === s ? "active" : ""}`} onClick={() => setStep(s)}>
            {s} µs
          </div>
        ))}
      </div>

      {rows.map((n) => {
        const p = n.data.params;
        const state = trims[n.id];
        const trim = state?.trim ?? 0;
        const pending = pendingTrim(state);
        const calc = n.data.blockType === "DELAY_CALC";
        const flash = calc && typeof p.flash === "string" && p.flash !== "none" ? p.flash : null;
        const assignment = flash ? flashTable[flash] : undefined;
        const base = calc
          ? `${t("block.DELAY_CALC")} · ${p.distance} mm${flash ? ` · ${flash} ${assignment ? `${assignment.latencyUs} µs` : "?"}` : ""}`
          : `${t("block.DELAY")} · ${p.duration} ${p.unit}`;
        return (
          <div
            key={n.id}
            className={`shoot-row ${active === n.id ? "active" : ""}`}
            onClick={() => setSelected(n.id)}
          >
            <div className="shoot-head">
              <span>{base} <span className="mono faint">#{n.id}</span></span>
              <span className={`mono ${trim ? "shoot-trim" : "faint"}`}>
                {trim > 0 ? "+" : ""}
                {trim} µs
              </span>
            </div>
            <div className="tuner-actions">
              <button className="tool-btn" disabled={!usable} onClick={() => nudge(n.id, -step)} title={t("shoot.earlier_hint")}>
                ◀ {t("shoot.earlier")}
              </button>
              <button className="tool-btn" disabled={!usable} onClick={() => nudge(n.id, step)} title={t("shoot.later_hint")}>
                {t("shoot.later")} ▶
              </button>
              <button className="tool-btn" disabled={!usable || pending === 0} onClick={() => undo(n.id)}>
                {t("shoot.undo")}
              </button>
            </div>
            {pending !== 0 && (
              <div className="tuner-actions">
                <button className="tool-btn" onClick={() => onKeep(n.id, "program", pending)}>
                  {t("shoot.keep_program")}
                </button>
                {assignment && (
                  <button className="tool-btn" title={t("shoot.keep_library_hint")} onClick={() => onKeep(n.id, "library", pending)}>
                    {t("shoot.keep_library", { flash: assignment.name, power: assignment.power })}
                  </button>
                )}
              </div>
            )}
          </div>
        );
      })}
      {error && <p className="io-error">{error}</p>}
    </div>
  );
}
