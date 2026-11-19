import { useCallback, useEffect, useRef, useState } from "react";
import { t } from "../i18n";
import { getSensorsFrame, probeInputFrame, watchInputFrame, watchStatusFrame, watchStopFrame } from "../protocol/commands";
import type { BlockNode } from "../model/graphAdapter";
import { expectedInputType, sensorMismatch } from "../model/sensorMatch";
import { SENSOR_ICONS } from "../ui/sensorIcons";

type Reply = { ok: boolean; [key: string]: unknown };

interface Props {
  node: BlockNode;
  /** Contrôleur connecté et à l'arrêt : la mesure prend le seuil de
   * l'entrée, le firmware la refuse pendant une séquence. */
  idle: boolean;
  sendFrame: (frame: Uint8Array) => Promise<Reply>;
  onChange: (nodeId: string, key: string, value: string | number) => void;
}

const FULL_SCALE_MV = 3300;
const WATCH_POLL_MS = 300;
/** Marge au-dessus du bruit : au moins 100 mV (le comparateur a ~48 mV
 * d'hystérésis), ou la moitié de l'amplitude du bruit si elle est plus
 * grande. Point de départ, à affiner à l'essai. */
const NOISE_MARGIN_MIN_MV = 100;

type Levels = { min: number; max: number };

/** « Entrée 3 » -> 3 ; null pour un canal qui n'est pas une entrée de la
 * carte V3 (noms de pc-editor/src/model/channelPools.ts). */
function inputNumber(channel: unknown): number | null {
  const m = /^Entrée ([1-6])$/.exec(String(channel ?? ""));
  return m ? Number(m[1]) : null;
}

function pct(mv: number): string {
  return `${Math.max(0, Math.min(100, (mv / FULL_SCALE_MV) * 100))}%`;
}

/** Aide au réglage du seuil d'un bloc Entrée (2026-11-02), carte V3 :
 *  - « Mesurer » affiche en direct le niveau mini/maxi du signal (bruit,
 *    lumière ambiante, faisceau présent ou coupé) ;
 *  - « Seuil au-dessus du bruit » et les niveaux A/B (barrière : faisceau
 *    reçu puis coupé, seuil au milieu) proposent une valeur ;
 *  - « Tester » arme le compteur de fronts au seuil choisi, pour vérifier
 *    sur un vrai évènement bref (ballon) que l'entrée déclenche.
 * La carte ne lit pas le signal analogique : le firmware balaie le seuil
 * du comparateur (tf_input_test.h), d'où une mesure par paliers de ~13 mV
 * et qui demande un signal qui dure ou se répète. */
export function InputTunerPanel({ node, idle, sendFrame, onChange }: Props) {
  const params = node.data.params;
  const input = inputNumber(params.channel);
  const manual = params.tuning === "manual";
  const gain = manual ? Number(params.gain ?? 1) || 1 : 1;
  const pullup = manual && params.pullup === "on";
  const threshold = manual ? Number(params.threshold ?? FULL_SCALE_MV) : null;
  const edge = params.front === "falling" ? "falling" : "rising";

  const [measuring, setMeasuring] = useState(false);
  const [levels, setLevels] = useState<Levels | null>(null);
  const [levelA, setLevelA] = useState<number | null>(null);
  const [levelB, setLevelB] = useState<number | null>(null);
  const [watching, setWatching] = useState(false);
  const [edges, setEdges] = useState<number | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [sensor, setSensor] = useState<string | null>(null);
  const watchingRef = useRef(false);

  const usable = idle && input !== null;

  /* Capteur détecté par la carte sur cette entrée (GET_SENSORS, toutes les 2 s
   * quand le contrôleur est connecté et à l'arrêt). Lecture seule. */
  useEffect(() => {
    if (!idle || input === null) return;
    let cancelled = false;
    const read = async () => {
      try {
        const reply = await sendFrame(getSensorsFrame());
        if (cancelled || !reply.ok || !Array.isArray(reply.sensors)) return;
        const row = (reply.sensors as Array<{ input: number; sensor: string }>).find((s) => s.input === input);
        setSensor(row ? String(row.sensor) : null);
      } catch {
        /* déconnecté : rien à afficher */
      }
    };
    read();
    const id = setInterval(read, 2000);
    return () => {
      cancelled = true;
      clearInterval(id);
    };
  }, [idle, input, sendFrame]);
  /* Hors connexion ou séquence, le dernier capteur lu n'est plus affiché. */
  const shownSensor = usable ? sensor : null;
  const autoType = params.type === "auto";
  const mismatch = shownSensor !== null && !autoType ? sensorMismatch(params.type, shownSensor) : null;

  /* Type « Auto » : suit le capteur reconnu (table de sensorMatch.ts). La valeur
   * écrite est gardée ici ; si le capteur disparaît (absent, ou type sans
   * correspondance), le type revient à « Auto ». Un choix manuel après coup
   * n'est jamais écrasé. Connecté et à l'arrêt seulement (shownSensor). */
  const writtenTypeRef = useRef<string | null>(null);
  useEffect(() => {
    if (shownSensor === null) return;
    const expected = expectedInputType(shownSensor);
    if (autoType) {
      if (expected !== null) {
        onChange(node.id, "type", expected);
        writtenTypeRef.current = expected;
      }
      return;
    }
    if (writtenTypeRef.current === null) return;
    if (params.type !== writtenTypeRef.current) {
      writtenTypeRef.current = null; /* choix manuel : on ne touche plus au type */
    } else if (expected === null) {
      onChange(node.id, "type", "auto");
      writtenTypeRef.current = null;
    }
  }, [autoType, shownSensor, params.type, node.id, onChange]);
  /* Déconnexion ou séquence lancée : tout se suspend sans rien effacer. */
  const measuringNow = measuring && usable;
  const watchingNow = watching && usable;

  /* Mesure en continu : une commande à la fois, la suivante dès la
   * réponse (chacune dure ~0,4 s côté firmware). */
  useEffect(() => {
    if (!measuringNow || input === null) return;
    let cancelled = false;
    const loop = async () => {
      while (!cancelled) {
        try {
          const reply = await sendFrame(probeInputFrame(input, gain, pullup));
          if (cancelled) return;
          if (reply.ok) {
            setLevels({ min: Number(reply.min_mv), max: Number(reply.max_mv) });
            setError(null);
          } else {
            setError(String(reply.error ?? "?"));
            setMeasuring(false);
            return;
          }
        } catch (err) {
          if (!cancelled) {
            setError(err instanceof Error ? err.message : String(err));
            setMeasuring(false);
          }
          return;
        }
      }
    };
    loop();
    return () => {
      cancelled = true;
    };
  }, [measuringNow, input, gain, pullup, sendFrame]);

  const stopWatch = useCallback(async () => {
    if (!watchingRef.current) return;
    watchingRef.current = false;
    setWatching(false);
    try {
      await sendFrame(watchStopFrame());
    } catch {
      /* déconnecté : rien à rendre */
    }
  }, [sendFrame]);

  useEffect(() => {
    if (!watchingNow) return;
    const id = setInterval(async () => {
      try {
        const reply = await sendFrame(watchStatusFrame());
        if (!reply.ok || !watchingRef.current) return;
        if (Number(reply.input) === 0) {
          watchingRef.current = false; /* fini côté contrôleur (START) */
          setWatching(false);
        } else {
          setEdges(Number(reply.edges));
        }
      } catch (err) {
        setError(err instanceof Error ? err.message : String(err));
      }
    }, WATCH_POLL_MS);
    return () => clearInterval(id);
  }, [watchingNow, sendFrame]);

  /* Changement de réglage ou fermeture du panneau (App.tsx le remonte à
   * chaque changement de bloc ou de canal) : le test s'arrête et l'entrée
   * retrouve ses réglages normaux. Un START côté contrôleur y met fin
   * aussi ; WATCH_STATUS le signale par "input":0. */
  useEffect(() => () => void stopWatch(), [gain, pullup, threshold, edge, stopWatch]);

  const startWatch = async () => {
    if (input === null || threshold === null) return;
    setMeasuring(false);
    try {
      const reply = await sendFrame(watchInputFrame(input, gain, pullup, threshold, edge));
      if (reply.ok) {
        watchingRef.current = true;
        setWatching(true);
        setEdges(0);
        setError(null);
      } else {
        setError(String(reply.error ?? "?"));
      }
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    }
  };

  const setThreshold = (mv: number) => {
    const clamped = Math.round(Math.max(0, Math.min(FULL_SCALE_MV, mv)));
    if (!manual) onChange(node.id, "tuning", "manual");
    onChange(node.id, "threshold", clamped);
  };

  const mid = levels ? Math.round((levels.min + levels.max) / 2) : null;

  if (input === null) {
    return (
      <div className="panel">
        <h2>{t("tuner.title")}</h2>
        <p className="empty-hint">{t("tuner.not_v3_input")}</p>
      </div>
    );
  }

  return (
    <div className="panel tuner">
      <h2>
        {t("tuner.title")}
        <span className="mono faint">{String(params.channel)}</span>
      </h2>

      {!idle && <p className="empty-hint">{t("tuner.needs_idle")}</p>}

      <div className="tuner-bar" title={t("tuner.bar_hint")}>
        {levels && (
          <div
            className="tuner-range"
            style={{ left: pct(levels.min), width: `calc(${pct(levels.max)} - ${pct(levels.min)})` }}
          />
        )}
        {threshold !== null && <div className="tuner-mark threshold" style={{ left: pct(threshold) }} />}
        {levelA !== null && <div className="tuner-mark level-a" style={{ left: pct(levelA) }} />}
        {levelB !== null && <div className="tuner-mark level-b" style={{ left: pct(levelB) }} />}
      </div>
      <div className="tuner-scale mono faint">
        <span>0</span>
        <span>1650</span>
        <span>3300 mV</span>
      </div>

      <div className="tuner-values mono">
        <span>{t("tuner.min")} {levels ? levels.min : "—"}</span>
        <span>{t("tuner.max")} {levels ? levels.max : "—"}</span>
        <span className="threshold">{t("tuner.threshold")} {threshold ?? t("tuner.auto")}</span>
      </div>

      {shownSensor !== null && (
        <div className="sensor-line">
          <span className="sensor-icon">{(SENSOR_ICONS[shownSensor] ?? SENSOR_ICONS.inconnu)()}</span>
          <span className="sensor-label">{t("tuner.sensor_label")}</span>{" "}
          <strong className="sensor-name">{shownSensor}</strong>
        </div>
      )}
      {mismatch && (
        <p className="io-error">
          {t("tuner.mismatch", {
            expected: t(`field.input_type.${mismatch.expected}`),
            detected: t(`field.input_type.${mismatch.detected}`),
          })}
        </p>
      )}

      <div className="tuner-actions">
        <button className="tool-btn" disabled={!usable || watchingNow} onClick={() => setMeasuring(!measuringNow)}>
          {measuringNow ? t("tuner.measure_stop") : t("tuner.measure")}
        </button>
        <button
          className="tool-btn"
          disabled={!levels}
          title={t("tuner.above_noise_hint")}
          onClick={() =>
            levels &&
            setThreshold(levels.max + Math.max(NOISE_MARGIN_MIN_MV, (levels.max - levels.min) / 2))
          }
        >
          {t("tuner.above_noise")}
        </button>
      </div>

      <div className="tuner-actions">
        <button className="tool-btn" disabled={mid === null} title={t("tuner.level_hint")} onClick={() => setLevelA(mid)}>
          {t("tuner.level_a")} {levelA ?? ""}
        </button>
        <button className="tool-btn" disabled={mid === null} title={t("tuner.level_hint")} onClick={() => setLevelB(mid)}>
          {t("tuner.level_b")} {levelB ?? ""}
        </button>
        <button
          className="tool-btn"
          disabled={levelA === null || levelB === null}
          onClick={() => levelA !== null && levelB !== null && setThreshold((levelA + levelB) / 2)}
        >
          {t("tuner.middle")}
        </button>
      </div>

      <div className="tuner-actions">
        {watchingNow ? (
          <button className="tool-btn" onClick={stopWatch}>
            {t("tuner.watch_stop")}
          </button>
        ) : (
          <button
            className="tool-btn"
            disabled={!usable || threshold === null}
            title={threshold === null ? t("tuner.watch_needs_manual") : t("tuner.watch_hint")}
            onClick={startWatch}
          >
            {t("tuner.watch")}
          </button>
        )}
        {watchingNow && (
          <span className={`pill ${edges ? "on" : "unknown"}`}>
            {edges ? t("tuner.triggered", { count: edges }) : t("tuner.waiting")}
          </span>
        )}
      </div>

      {error && <p className="io-error">{error}</p>}
    </div>
  );
}
