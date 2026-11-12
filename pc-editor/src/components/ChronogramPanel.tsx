import { t } from "../i18n";
import { buildChronogram, type ChronoMark } from "../model/chronogram.ts";
import type { LogEvent } from "./LogPanel.tsx";

const LABEL_W = 110;
const PLOT_W = 420;
const ROW_H = 26;
const PAD = 8;

/** Position x (px dans la zone de tracé) d'un instant, en µs. */
const xOf = (us: number, span: number) => (us / span) * PLOT_W;

function markShape(m: ChronoMark, span: number, y: number, key: number) {
  const top = y + 6;
  const h = ROW_H - 12;
  if (m.kind === "pulse") {
    const x = xOf(m.start, span);
    const w = Math.max(2, xOf(m.width, span));
    return (
      <rect key={key} className="chrono-pulse" x={x} y={top} width={w} height={h} rx={2}>
        <title>{`${(m.start / 1000).toFixed(1)} ms → ${((m.start + m.width) / 1000).toFixed(1)} ms`}</title>
      </rect>
    );
  }
  if (m.kind === "input") {
    const x = xOf(m.at, span);
    return (
      <polygon key={key} className="chrono-input" points={`${x - 4},${y + 3} ${x + 4},${y + 3} ${x},${y + ROW_H - 3}`}>
        <title>{`${(m.at / 1000).toFixed(1)} ms`}</title>
      </polygon>
    );
  }
  const x = xOf(m.at, span);
  return (
    <line key={key} className={m.on ? "chrono-level-on" : "chrono-level-off"} x1={x} x2={x} y1={top - 3} y2={top + h + 3}>
      <title>{`${(m.at / 1000).toFixed(1)} ms : ${m.on ? t("chrono.on") : t("chrono.off")}`}</title>
    </line>
  );
}

/** Chronogramme de la dernière séquence : une ligne par canal, les impulsions
 * en barres, les changements de niveau en traits, les entrées en triangles.
 * Les instants viennent du firmware (µs depuis le démarrage), voir
 * model/chronogram.ts. */
export function ChronogramPanel({ events }: { events: LogEvent[] }) {
  const { rows, span } = buildChronogram(events);
  if (rows.length === 0) {
    return <p className="empty-hint">{t("chrono.empty")}</p>;
  }
  const width = LABEL_W + PLOT_W + PAD * 2;
  const height = rows.length * ROW_H + 26;
  const ticks = [0, 0.25, 0.5, 0.75, 1].map((f) => f * span);
  return (
    <svg className="chrono" viewBox={`0 0 ${width} ${height}`} width="100%" role="img" aria-label={t("chrono.title")}>
      {rows.map((row, i) => {
        const y = i * ROW_H;
        return (
          <g key={row.channel}>
            <rect x={0} y={y} width={width} height={ROW_H} className={i % 2 ? "chrono-band" : "chrono-band alt"} />
            <text x={PAD} y={y + ROW_H / 2 + 4} className="chrono-label">{row.channel}</text>
            <line x1={LABEL_W} x2={LABEL_W + PLOT_W} y1={y + ROW_H - 1} y2={y + ROW_H - 1} className="chrono-axis" />
            <g transform={`translate(${LABEL_W},0)`}>
              {row.marks.map((m, k) => markShape(m, span, y, k))}
            </g>
          </g>
        );
      })}
      {ticks.map((us, i) => (
        <g key={i} transform={`translate(${LABEL_W + xOf(us, span)},${rows.length * ROW_H})`}>
          <line y2={4} className="chrono-axis" />
          <text y={16} className="chrono-tick" textAnchor={i === 0 ? "start" : i === 4 ? "end" : "middle"}>
            {t("chrono.ms", { ms: (us / 1000).toFixed(1) })}
          </text>
        </g>
      ))}
    </svg>
  );
}
