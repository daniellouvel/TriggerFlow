import { useEffect, useRef, useState } from "react";
import { t } from "../i18n";
import { deriveChannels } from "../model/channels";
import { getInputsFrame, getOutputsFrame, setOutputFrame, setPlugFrame } from "../protocol/commands";
import type { BlockNode } from "../model/graphAdapter";

type Reply = { ok: boolean; [key: string]: unknown };

interface Props {
  nodes: BlockNode[];
  connected: boolean;
  /** Prises connectées de l'éditeur : commandées à la main en mode manuel (2026-11-15). */
  plugs?: { name: string; address: string }[];
  /** Rafraîchissement automatique des entrées, en ms ; 0 = jamais (2026-11-15). */
  refreshMs?: number;
  /** Suspend le rafraîchissement automatique pendant une séquence. */
  pauseWhileRunning?: boolean;
  /** Une séquence est en cours (RUNNING ou PAUSED). */
  running?: boolean;
  sendFrame: (frame: Uint8Array) => Promise<Reply>;
}

const POLL_INTERVAL_MS = 700;

/** Live I/O monitor (docs/mockups/block-editor-preview.html's "E/S en
 * direct" panel, ported to the real app -- decided 2026-09-17). Polls
 * GET_INPUTS while manual mode is on; SET_OUTPUT is manual-mode only and
 * refused by the device while a sequence is running. There is no
 * GET_CHANNELS command, so the channel list comes from the graph itself
 * (`deriveChannels`), not from the device. */
export function IoMonitorPanel({ nodes, connected, sendFrame, plugs = [], refreshMs = 0, pauseWhileRunning = true, running = false }: Props) {
  const [manualMode, setManualMode] = useState(false);
  const [inputValues, setInputValues] = useState<Record<string, boolean | number>>({});
  const [outputValues, setOutputValues] = useState<Record<string, boolean>>({});
  /* Dernière commande donnée à chaque prise : la carte ne renvoie pas leur état (2026-11-15). */
  const [plugValues, setPlugValues] = useState<Record<string, boolean>>({});
  const [error, setError] = useState<string | null>(null);
  const busyRef = useRef(false);

  const { inputs, outputs } = deriveChannels(nodes);
  /* Lecture seule pendant une séquence : jamais de commande en plus du moteur (2026-11-15). */
  const autoPoll = refreshMs > 0 && connected && !(pauseWhileRunning && running);
  const polling = connected && (manualMode || autoPoll);
  const interval = manualMode ? POLL_INTERVAL_MS : refreshMs;

  useEffect(() => {
    if (!polling) return;
    let cancelled = false;
    const poll = async () => {
      if (busyRef.current) return;
      busyRef.current = true;
      try {
        const reply = await sendFrame(getInputsFrame());
        if (cancelled) return;
        if (reply.ok && reply.inputs && typeof reply.inputs === "object") {
          setInputValues(reply.inputs as Record<string, boolean | number>);
          setError(null);
        } else if (!reply.ok) {
          setError(String(reply.error ?? "?"));
        }
        /* Niveau réel des sorties : même cadence, lecture seule (2026-11-15). */
        const outs = await sendFrame(getOutputsFrame());
        if (cancelled) return;
        if (outs.ok && outs.outputs && typeof outs.outputs === "object") {
          setOutputValues(outs.outputs as Record<string, boolean>);
        }
      } catch (err) {
        if (!cancelled) setError(err instanceof Error ? err.message : String(err));
      } finally {
        busyRef.current = false;
      }
    };
    poll();
    const id = setInterval(poll, interval);
    return () => {
      cancelled = true;
      clearInterval(id);
    };
  }, [polling, sendFrame, interval]);

  const togglePlug = async (address: string) => {
    const next = !plugValues[address];
    try {
      const reply = await sendFrame(setPlugFrame(address, next));
      if (reply.ok) {
        setPlugValues((v) => ({ ...v, [address]: next }));
        setError(null);
      } else {
        setError(String(reply.error ?? "?"));
      }
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    }
  };

  const toggleOutput = async (channel: string) => {
    const next = !outputValues[channel];
    try {
      const reply = await sendFrame(setOutputFrame(channel, next ? "on" : "off"));
      if (reply.ok) {
        setOutputValues((v) => ({ ...v, [channel]: next }));
        setError(null);
      } else {
        setError(String(reply.error ?? "?"));
      }
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    }
  };

  return (
    <div className="panel">
      <div className="manual-toggle">
        {t("io.manual_mode")}
        <div
          className={`switch ${manualMode ? "on" : ""} ${!connected ? "disabled" : ""}`}
          onClick={() => connected && setManualMode((m) => !m)}
        />
      </div>

      <table className="io-table">
        <thead>
          <tr>
            <th>{t("io.col_channel")}</th>
            <th>{t("io.col_type")}</th>
            <th>{t("io.col_state")}</th>
          </tr>
        </thead>
        <tbody>
          {inputs.map((ch) => {
            const raw = inputValues[ch.name];
            const known = polling && raw !== undefined;
            const label = !known ? t("io.unknown") : ch.analog ? String(raw) : raw ? t("io.high") : t("io.low");
            const pillClass = !known ? "unknown" : ch.analog ? "on" : raw ? "on" : "off";
            return (
              <tr key={`in:${ch.name}`}>
                <td className="mono">{ch.name}</td>
                <td>{t("io.type_input")}</td>
                <td><span className={`pill ${pillClass}`}>{label}</span></td>
              </tr>
            );
          })}
          {outputs.map((ch) => {
            const on = outputValues[ch.name];
            /* Hors lecture active, la valeur gardée est une ancienne commande, pas un niveau lu. */
            const known = polling && on !== undefined;
            return (
              <tr key={`out:${ch.name}`}>
                <td className="mono">{ch.name}</td>
                <td>{t("io.type_output")}</td>
                <td>
                  {manualMode ? (
                    <div
                      className={`switch small ${on ? "on" : ""}`}
                      onClick={() => toggleOutput(ch.name)}
                      title={t("io.output_hint")}
                    />
                  ) : (
                    <span className={`pill ${known ? (on ? "on" : "off") : "unknown"}`}>
                      {known ? (on ? t("io.high") : t("io.low")) : t("io.unknown")}
                    </span>
                  )}
                </td>
              </tr>
            );
          })}
          {manualMode && plugs.map((p) => {
            const on = plugValues[p.address] ?? false;
            return (
              <tr key={`plug:${p.address}`}>
                <td className="mono">{p.name || p.address}</td>
                <td>{t("io.type_plug")}</td>
                <td>
                  <div className={`switch small ${on ? "on" : ""}`} onClick={() => togglePlug(p.address)} title={t("io.plug_hint")} />
                </td>
              </tr>
            );
          })}
        </tbody>
      </table>
      {inputs.length + outputs.length === 0 && <p className="empty-hint">{t("io.no_channels")}</p>}

      {error && <p className="io-error">{error}</p>}
    </div>
  );
}
