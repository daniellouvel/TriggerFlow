import { useEffect, useRef, useState } from "react";
import { t } from "../i18n";
import { deriveChannels } from "../model/channels";
import { getInputsFrame, setOutputFrame } from "../protocol/commands";
import type { BlockNode } from "../model/graphAdapter";

type Reply = { ok: boolean; [key: string]: unknown };

interface Props {
  nodes: BlockNode[];
  connected: boolean;
  sendFrame: (frame: Uint8Array) => Promise<Reply>;
}

const POLL_INTERVAL_MS = 700;

/** Live I/O monitor (docs/mockups/block-editor-preview.html's "E/S en
 * direct" panel, ported to the real app -- decided 2026-09-17). Polls
 * GET_INPUTS while manual mode is on; SET_OUTPUT is manual-mode only and
 * refused by the device while a sequence is running. There is no
 * GET_CHANNELS command, so the channel list comes from the graph itself
 * (`deriveChannels`), not from the device. */
export function IoMonitorPanel({ nodes, connected, sendFrame }: Props) {
  const [manualMode, setManualMode] = useState(false);
  const [activeTab, setActiveTab] = useState<"inputs" | "outputs">("inputs");
  const [inputValues, setInputValues] = useState<Record<string, boolean | number>>({});
  const [outputValues, setOutputValues] = useState<Record<string, boolean>>({});
  const [error, setError] = useState<string | null>(null);
  const busyRef = useRef(false);

  const { inputs, outputs } = deriveChannels(nodes);
  const polling = connected && manualMode;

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
      } catch (err) {
        if (!cancelled) setError(err instanceof Error ? err.message : String(err));
      } finally {
        busyRef.current = false;
      }
    };
    poll();
    const id = setInterval(poll, POLL_INTERVAL_MS);
    return () => {
      cancelled = true;
      clearInterval(id);
    };
  }, [polling, sendFrame]);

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

      <div className="io-tabs">
        <div className={`io-tab ${activeTab === "inputs" ? "active" : ""}`} onClick={() => setActiveTab("inputs")}>
          {t("io.tab.inputs")}
        </div>
        <div className={`io-tab ${activeTab === "outputs" ? "active" : ""}`} onClick={() => setActiveTab("outputs")}>
          {t("io.tab.outputs")}
        </div>
      </div>

      <div className="io-list">
        {activeTab === "inputs" &&
          (inputs.length === 0 ? (
            <p className="empty-hint">{t("io.no_channels")}</p>
          ) : (
            inputs.map((ch) => {
              const raw = inputValues[ch.name];
              const known = polling && raw !== undefined;
              const label = !known ? t("io.unknown") : ch.analog ? String(raw) : raw ? t("io.high") : t("io.low");
              const pillClass = !known ? "unknown" : ch.analog ? "on" : raw ? "on" : "off";
              return (
                <div className="io-row" key={ch.name}>
                  <span className="io-name mono">{ch.name}</span>
                  <span className={`pill ${pillClass}`}>{label}</span>
                </div>
              );
            })
          ))}

        {activeTab === "outputs" &&
          (outputs.length === 0 ? (
            <p className="empty-hint">{t("io.no_channels")}</p>
          ) : (
            outputs.map((ch) => {
              const on = outputValues[ch.name] ?? false;
              return (
                <div className="io-row" key={ch.name}>
                  <span className="io-name mono">{ch.name}</span>
                  <div
                    className={`switch small ${on ? "on" : ""} ${!manualMode ? "disabled" : ""}`}
                    onClick={() => manualMode && toggleOutput(ch.name)}
                    title={manualMode ? "" : t("io.manual_mode_required")}
                  />
                </div>
              );
            })
          ))}
      </div>

      {error && <p className="io-error">{error}</p>}
    </div>
  );
}
