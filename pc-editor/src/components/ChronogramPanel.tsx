import { useEffect, useRef, useState } from "react";
import { t } from "../i18n";
import { buildChronogram, type ChronoMark, type DelayInfo, type PlugInfo } from "../model/chronogram.ts";
import type { LogEvent } from "./LogPanel.tsx";

const ROW_H = 26;
/* Hauteur d'une ligne dans la fenêtre agrandie (2026-11-12). */
const ROW_H_LARGE = 46;
/* Coordonnées internes du tracé, indépendantes de la taille à l'écran : le
 * SVG est étiré (preserveAspectRatio="none") et les traits gardent leur
 * épaisseur grâce à vector-effect (classe .chrono-axis, .chrono-level-*). */
const VIEW_W = 1000;
const ZOOM_STEPS = [1, 2, 4, 8, 16, 32, 64];

/* Unités d'affichage du temps (2026-11-12). Les instants restent en µs ; seul
 * l'affichage change. Les symboles d'unité ne sont pas du texte traduisible. */
type TimeUnit = "us" | "ms" | "s";
const UNIT_DIV: Record<TimeUnit, number> = { us: 1, ms: 1000, s: 1000000 };
const UNIT_DECIMALS: Record<TimeUnit, number> = { us: 0, ms: 2, s: 3 };
const UNIT_SYMBOL: Record<TimeUnit, string> = { us: "µs", ms: "ms", s: "s" };

/* Géométrie de la fenêtre agrandie (2026-11-12) : position et taille, gardées
 * d'une session à l'autre sur ce poste. Préférence d'affichage seulement ; le
 * stockage peut être indisponible (navigation privée), d'où les try/catch. */
type WinGeom = { x: number; y: number; w: number; h: number };
const WIN_KEY = "tf.chrono.window";
function loadGeom(): WinGeom | null {
  try {
    const g = JSON.parse(localStorage.getItem(WIN_KEY) ?? "null");
    if (g && [g.x, g.y, g.w, g.h].every((v) => typeof v === "number" && Number.isFinite(v))) return clampGeom(g as WinGeom);
  } catch {
    /* stockage indisponible : fenêtre centrée par défaut */
  }
  return null;
}
/* Une géométrie hors écran ou plus grande que lui (valeur corrompue) est ramenée
 * dans la fenêtre du navigateur. */
function clampGeom(g: WinGeom): WinGeom {
  const w = Math.min(Math.max(360, g.w), window.innerWidth - 24);
  const h = Math.min(Math.max(200, g.h), window.innerHeight - 24);
  const x = Math.min(Math.max(0, g.x), window.innerWidth - w);
  const y = Math.min(Math.max(0, g.y), window.innerHeight - h);
  return { x, y, w, h };
}
function saveGeom(g: WinGeom) {
  try {
    localStorage.setItem(WIN_KEY, JSON.stringify(g));
  } catch {
    /* stockage indisponible : la position n'est simplement pas gardée */
  }
}

/** Position (0..1) d'un instant dans la durée totale. */
const frac = (us: number, span: number) => us / span;

type Fmt = (us: number) => string;

/* Infobulle d'un nom de canal (2026-11-12) : instant du premier et du dernier
 * événement de la ligne, pour lire un écart exact sans zoomer. */
/* Heure exacte d'une action, en microsecondes entières (refonte, 2026-11-15) :
 * l'infobulle donne le temps exact, pas un arrondi en secondes. */
function exactUs(us: number): string {
  return `${Math.round(us).toLocaleString("fr-FR")} µs`;
}

function rowSpanText(marks: ChronoMark[], fmt: Fmt): string {
  if (marks.length === 0) return "";
  const starts = marks.map((m) => (m.kind === "input" || m.kind === "plug" ? m.at : m.start));
  const ends = marks.map((m) => (m.kind === "input" || m.kind === "plug" ? m.at : m.kind === "pulse" ? m.start + m.width : m.end));
  return `${fmt(Math.min(...starts))} → ${fmt(Math.max(...ends))}`;
}

function markShape(m: ChronoMark, span: number, y: number, key: number, rowH: number, fmt: Fmt, name: string, color?: string) {
  const top = y + Math.round(rowH / 4);
  const h = rowH - Math.round(rowH / 2);
  /* Couleur du bloc (2026-11-12) : remplace la couleur par défaut de la classe. */
  const fill = color ? { fill: color } : undefined;
  /* Infobulle : le nom du canal (ou du délai) en tête (2026-11-12). */
  const head = `${name} : `;
  if (m.kind === "pulse") {
    const x = frac(m.start, span) * VIEW_W;
    /* Largeur minimale : une impulsion de quelques ms ne doit pas disparaître
     * à l'échelle de la durée totale (voir le zoom pour le détail). */
    const w = Math.max(8, frac(m.width, span) * VIEW_W);
    return (
      <rect key={key} className="chrono-pulse" style={fill} x={x} y={top} width={w} height={h} rx={2}>
        <title>{`${head}${exactUs(m.start)} → ${exactUs(m.start + m.width)} · durée saisie ${fmt(m.width)}`}</title>
      </rect>
    );
  }
  if (m.kind === "plug") {
    /* Commande de prise (2026-11-13) : un rond plein pour « allumer », un rond
     * creux pour « éteindre ». Un instant, pas une durée. */
    const x = frac(m.at, span) * VIEW_W;
    const cy = y + rowH / 2;
    const plugFill = m.on ? { fill: color ?? "currentColor" } : { fill: "none", stroke: color ?? "currentColor", strokeWidth: 2 };
    return (
      <circle key={key} className="chrono-plug" style={plugFill} cx={x} cy={cy} r={5}>
        <title>{`${head}${exactUs(m.at)} : ${m.on ? "allumer" : "éteindre"}`}</title>
      </circle>
    );
  }
  if (m.kind === "input") {
    const x = frac(m.at, span) * VIEW_W;
    return (
      <polygon key={key} className="chrono-input" style={fill} points={`${x - 6},${y + 3} ${x + 6},${y + 3} ${x},${y + rowH - 3}`}>
        <title>{`${head}${fmt(m.at)}`}</title>
      </polygon>
    );
  }
  const x = frac(m.start, span) * VIEW_W;
  if (m.kind === "delay") {
    const w = Math.max(2, frac(m.end - m.start, span) * VIEW_W);
    return (
      <rect key={key} className="chrono-delay" style={fill} x={x} y={top} width={w} height={h} rx={1}>
        <title>{`${head}${fmt(m.start)} → ${fmt(m.end)}`}</title>
      </rect>
    );
  }
  const w = Math.max(2, frac(m.end - m.start, span) * VIEW_W);
  return (
    <rect key={key} className="chrono-high" style={fill} x={x} y={top} width={w} height={h} rx={1}>
      <title>{`${head}${fmt(m.start)} → ${fmt(m.end)} : ${t("chrono.on")}`}</title>
    </rect>
  );
}

/** Chronogramme de la dernière séquence : une ligne par canal, les impulsions
 * en barres, les changements de niveau en traits, les entrées en triangles.
 * Zoom horizontal (2026-11-12) : « + » et « − » multiplient la largeur du
 * tracé, qui défile ; les noms des canaux restent fixes à gauche. Les
 * instants viennent du firmware (µs depuis le démarrage), voir
 * model/chronogram.ts. */
export function ChronogramPanel({
  events,
  delays,
  channelColors,
  plugs,
}: {
  events: LogEvent[];
  delays?: Map<number, DelayInfo>;
  channelColors?: Map<string, string>;
  plugs?: Map<number, PlugInfo>;
}) {
  const [zoomIndex, setZoomIndex] = useState(0);
  const [large, setLarge] = useState(false);
  /* Unité d'affichage du temps (2026-11-12) : µs, ms ou s. */
  const [unit, setUnit] = useState<TimeUnit>("ms");
  /* Taille de la fenêtre graphe, partagée avec la fenêtre agrandie (2026-11-12) :
   * réglée au coin bas-droit dans l'une, reprise dans l'autre. null = taille du contenu. */
  const [frameSize, setFrameSize] = useState<{ w: number; h: number } | null>(null);
  const frameRef = useRef<HTMLDivElement>(null);
  const cornerDrag = useRef(false);
  /* Fenêtre agrandie : géométrie mémorisée, glissement par la barre d'outils. */
  const [geom, setGeom] = useState<WinGeom | null>(() => loadGeom());
  const panelRef = useRef<HTMLDivElement>(null);
  const dragWin = useRef<{ dx: number; dy: number } | null>(null);
  const zoom = ZOOM_STEPS[zoomIndex];

  /* Chaque changement de géométrie est gardé sur ce poste. */
  useEffect(() => {
    if (geom) saveGeom(geom);
  }, [geom]);

  /* Redimensionnement au coin de la fenêtre agrandie : taille mémorisée. */
  useEffect(() => {
    const el = panelRef.current;
    if (!large || !el) return;
    const ro = new ResizeObserver(() => {
      const r = el.getBoundingClientRect();
      setGeom(clampGeom({ x: r.left, y: r.top, w: Math.round(r.width), h: Math.round(r.height) }));
    });
    ro.observe(el);
    return () => ro.disconnect();
  }, [large]);

  /* Fin d'un glissement sur le coin : on mémorise la taille obtenue. */
  useEffect(() => {
    const up = () => {
      if (!cornerDrag.current) return;
      cornerDrag.current = false;
      const el = frameRef.current;
      if (el) setFrameSize({ w: el.offsetWidth, h: el.offsetHeight });
    };
    window.addEventListener("pointerup", up);
    return () => window.removeEventListener("pointerup", up);
  }, []);
  const { rows, span } = buildChronogram(events, delays, channelColors, plugs);

  /* Échap ferme la fenêtre agrandie. */
  useEffect(() => {
    if (!large) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === "Escape") setLarge(false);
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, [large]);

  if (rows.length === 0) {
    return <p className="empty-hint">{t("chrono.empty")}</p>;
  }

  const rowH = large ? ROW_H_LARGE : ROW_H;
  const height = rows.length * rowH;
  /* Graduations : un nombre croissant avec le zoom, réparties sur la durée. */
  const tickCount = Math.min(24, 4 * zoom);
  const ticks = Array.from({ length: tickCount + 1 }, (_, i) => (i / tickCount) * span);
  const fmt: Fmt = (us) => t("chrono.time", { v: (us / UNIT_DIV[unit]).toFixed(UNIT_DECIMALS[unit]), unit: UNIT_SYMBOL[unit] });

  return (
    <div
      ref={panelRef}
      className={large ? "chrono-panel chrono-large" : "chrono-panel"}
      style={
        large
          ? {
              left: geom ? Math.min(Math.max(0, geom.x), window.innerWidth - 80) : (window.innerWidth - Math.min(window.innerWidth * 0.92, 1100)) / 2,
              top: geom ? Math.min(Math.max(0, geom.y), window.innerHeight - 40) : window.innerHeight * 0.05,
              width: geom ? geom.w : Math.min(window.innerWidth * 0.92, 1100),
              height: geom ? geom.h : undefined,
              transform: "none",
              maxHeight: geom ? "none" : undefined,
            }
          : undefined
      }
    >
      <div
        className="chrono-toolbar"
        onPointerDown={(e) => {
          /* Glisser la barre d'outils déplace la fenêtre agrandie (les boutons restent cliquables). */
          if (!large || (e.target as HTMLElement).closest("button, select")) return;
          const r = panelRef.current?.getBoundingClientRect();
          if (!r) return;
          e.currentTarget.setPointerCapture(e.pointerId);
          dragWin.current = { dx: e.clientX - r.left, dy: e.clientY - r.top };
        }}
        onPointerMove={(e) => {
          const d = dragWin.current;
          const r = panelRef.current?.getBoundingClientRect();
          if (!d || !r) return;
          setGeom(clampGeom({ x: e.clientX - d.dx, y: e.clientY - d.dy, w: r.width, h: r.height }));
        }}
        onPointerUp={() => {
          dragWin.current = null;
        }}
        onPointerCancel={() => {
          dragWin.current = null;
        }}
      >
        <button
          className="tool-btn chrono-enlarge"
          onClick={() => setLarge(!large)}
          title={t(large ? "chrono.close" : "chrono.enlarge")}
        >
          {large ? t("chrono.close") : t("chrono.enlarge")}
        </button>
        <button className="tool-btn" onClick={() => setZoomIndex((i) => Math.max(0, i - 1))} disabled={zoomIndex === 0} title={t("chrono.zoom_out")}>
          −
        </button>
        <button className="tool-btn" onClick={() => setZoomIndex(0)} disabled={zoomIndex === 0} title={t("chrono.zoom_reset")}>
          1:1
        </button>
        <button className="tool-btn" onClick={() => setZoomIndex((i) => Math.min(ZOOM_STEPS.length - 1, i + 1))} disabled={zoomIndex === ZOOM_STEPS.length - 1} title={t("chrono.zoom_in")}>
          +
        </button>
        <span className="chrono-zoom-readout mono">× {zoom}</span>
        <select className="chrono-unit" value={unit} onChange={(e) => setUnit(e.target.value as TimeUnit)} title={t("chrono.unit")} aria-label={t("chrono.unit")}>
          {(Object.keys(UNIT_SYMBOL) as TimeUnit[]).map((u) => (
            <option key={u} value={u}>
              {UNIT_SYMBOL[u]}
            </option>
          ))}
        </select>
      </div>
      {/* Fenêtre d'affichage (2026-11-12) : sa hauteur suit le graphe, et le coin
       * bas-droit (resize natif) la rend redimensionnable ; le contenu défile
       * dedans si la fenêtre est plus petite que le graphe. */}
      <div
        className="chrono-frame"
        ref={frameRef}
        style={!large && frameSize ? { width: frameSize.w, height: frameSize.h } : undefined}
        onPointerDown={(e) => {
          /* Glissement sur le coin bas-droit = redimensionnement natif. */
          const r = e.currentTarget.getBoundingClientRect();
          if (e.clientX > r.right - 20 && e.clientY > r.bottom - 20) cornerDrag.current = true;
        }}
      >
      <div className="chrono-body">
        <div className="chrono-labels" style={{ height }}>
          {rows.map((row) => (
            <div
              key={row.channel}
              className="chrono-label"
              title={rowSpanText(row.marks, fmt)}
              style={{ height: rowH, borderLeft: row.color ? `4px solid ${row.color}` : undefined }}
            >
              {row.channel}
            </div>
          ))}
        </div>
        <div className="chrono-scroll">
          <div className="chrono-inner" style={{ width: `${zoom * 100}%` }}>
            <svg
              className="chrono"
              viewBox={`0 0 ${VIEW_W} ${height}`}
              preserveAspectRatio="none"
              width="100%"
              height={height}
              style={{ height }}
              role="img"
              aria-label={t("chrono.title")}
            >
              {rows.map((row, i) => {
                const y = i * rowH;
                return (
                  <g key={row.channel}>
                    <rect x={0} y={y} width={VIEW_W} height={rowH} className={i % 2 ? "chrono-band" : "chrono-band alt"} />
                    <line x1={0} x2={VIEW_W} y1={y + rowH - 1} y2={y + rowH - 1} className="chrono-axis" />
                    {row.marks.map((m, k) => markShape(m, span, y, k, rowH, fmt, row.channel, row.color))}
                  </g>
                );
              })}
              {ticks.map((us, i) => (
                <line key={i} x1={frac(us, span) * VIEW_W} x2={frac(us, span) * VIEW_W} y1={0} y2={height} className="chrono-grid" />
              ))}
            </svg>
            <div className="chrono-ticks">
              {ticks.map((us, i) => (
                <span
                  key={i}
                  className="chrono-tick"
                  style={{ left: `${frac(us, span) * 100}%`, transform: i === 0 ? "none" : i === ticks.length - 1 ? "translateX(-100%)" : "translateX(-50%)" }}
                >
                  {fmt(us)}
                </span>
              ))}
            </div>
          </div>
        </div>
      </div>
      </div>
    </div>
  );
}
