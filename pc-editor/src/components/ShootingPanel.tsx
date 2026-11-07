import { useEffect, useState } from "react";
import { t } from "../i18n";
import { setTrimFrame } from "../protocol/commands";
import type { BlockNode } from "../model/graphAdapter";
import type { FlashTable } from "../model/flashLibrary";
import { pendingTrim, type KeepTarget, type TrimTable } from "../model/trims";
import type { ValveTable } from "../model/valveTable";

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
  /** Bloc sélectionné sur le canevas (2026-11-07) : la fenêtre n'affiche que ce bloc, s'il est réglable. */
  selectedId: string | null;
  /** Électrovannes du programme (2026-11-07) : une sortie « Vanne N » compense son temps d'ouverture. */
  valveTable: ValveTable;
  onKeep: (nodeId: string, target: KeepTarget, amountUs: number) => void;
}

const STEPS = [1, 10, 100];

/** Sortie en impulsion (2026-11-07) : sa correction de prise de vue est la durée de son impulsion. */
function isPulseOutput(n: BlockNode): boolean {
  return (
    ["VALVE", "DIGITAL_OUTPUT", "FLASH_TRIGGER", "CAMERA_TRIGGER"].includes(n.data.blockType) &&
    n.data.params.state === "pulse"
  );
}

/** Réglable en prise de vue : choix « Réglable en prise de vue » du bloc (2026-11-07), comme pour le délai. */
function isTrimmable(n: BlockNode): boolean {
  return n.data.blockType === "DELAY_CALC" || (n.data.params.live === "on" && (n.data.blockType === "DELAY" || isPulseOutput(n)));
}

/** Panneau « Prise de vue » (2026-11-02) : chaque Délai calculé, et chaque
 * Délai marqué « réglable en prise de vue », s'avance ou se recule en
 * direct (SET_TRIM, pris en compte au déclenchement suivant, même pendant
 * une séquence en boucle), sans renvoyer le programme. Flèches ← et →
 * sur la ligne choisie quand le canevas n'a pas le focus d'un champ.
 * « Garder » reporte la correction dans le programme (durée du délai,
 * correction du Délai calculé) ou, pour la part qui vient d'un flash, dans
 * la bibliothèque ; sinon elle disparaît au prochain envoi. */
export function ShootingPanel({ nodes, trims, onTrimsChange, nodeIndex, synced, connected, sendFrame, flashTable, valveTable, selectedId, onKeep }: Props) {
  /* Bloc sélectionné : un Délai réglable, ou une sortie Flash/Vanne dont on affiche les Délais calculés qui la compensent (2026-11-07). */
  const selected = nodes.find((n) => n.id === selectedId);
  const outputOfSelected =
    selected && (selected.data.blockType === "FLASH_TRIGGER" || selected.data.blockType === "VALVE")
      ? String(selected.data.params.channel ?? "")
      : null;
  const rows = nodes.filter(
    (n) =>
      isTrimmable(n) &&
      (n.id === selectedId ||
        (outputOfSelected !== null && n.data.blockType === "DELAY_CALC" && n.data.params.flash === outputOfSelected)),
  );
  const [step, setStep] = useState(10);
  const [error, setError] = useState<string | null>(null);

  const active = rows[0]?.id ?? null;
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
        /* Sortie « Vanne N » : son temps d'ouverture est en ms, la correction en µs. */
        const valve = flash && flash.startsWith("Vanne") ? valveTable[flash] : undefined;
        const compensation = flash
          ? assignment
            ? `${assignment.latencyUs} µs`
            : valve
              ? `${valve.openMs} ms`
              : "?"
          : "";
        const base = calc
          ? `${t("block.DELAY_CALC")} · ${p.distance} mm${flash ? ` · ${flash} ${compensation}` : ""}`
          : isPulseOutput(n)
            ? `${t(`block.${n.data.blockType}`)} · ${p.duration} ${p.unit}`
            : `${t("block.DELAY")} · ${p.duration} ${p.unit}`;
        return (
          <div key={n.id} className="shoot-row active">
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
                {valve && (
                  <button className="tool-btn" title={t("shoot.keep_valve_hint")} onClick={() => onKeep(n.id, "library", pending)}>
                    {t("shoot.keep_valve", { valve: valve.name, ms: valve.openMs })}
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
