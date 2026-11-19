import type { ReactElement } from "react";

/* Icônes des capteurs (2026-11-19) : une par type reconnu par la carte, même style que ui/icons.tsx. */
const base = {
  width: 16,
  height: 16,
  viewBox: "0 0 16 16",
  fill: "none",
  stroke: "currentColor",
  strokeWidth: 1.5,
  strokeLinecap: "round" as const,
  strokeLinejoin: "round" as const,
};

/* Clés = noms renvoyés par GET_SENSORS (firmware board_v3.c, SENSOR_NAMES). */
export const SENSOR_ICONS: Record<string, () => ReactElement> = {
  absent: () => (
    <svg {...base}><circle cx="8" cy="8" r="5.5" /><path d="M3.5 12.5l9-9" /></svg>
  ),
  contact: () => (
    <svg {...base}><circle cx="3.5" cy="11" r="1.3" /><circle cx="12.5" cy="11" r="1.3" /><path d="M4.8 10.2L11 5.5" /></svg>
  ),
  laser: () => (
    <svg {...base}><circle cx="3" cy="8" r="1.6" /><path d="M5 8h9M11.5 5.8L14 8l-2.5 2.2" /></svg>
  ),
  barriere_ir: () => (
    <svg {...base}><path d="M3 2.5v11M13 2.5v11" /><path d="M3 8h10" strokeDasharray="2 1.5" /></svg>
  ),
  lumiere: () => (
    <svg {...base}><circle cx="8" cy="8" r="2.6" /><path d="M8 1.5v1.8M8 12.7v1.8M1.5 8h1.8M12.7 8h1.8M3.4 3.4l1.3 1.3M11.3 11.3l1.3 1.3M3.4 12.6l1.3-1.3M11.3 4.7l1.3-1.3" /></svg>
  ),
  audio: () => (
    <svg {...base}><path d="M2.5 6h2.5l3.5-3v10l-3.5-3H2.5z" /><path d="M11 5.5c1 1 1 4 0 5M12.8 3.8c2 2 2 6.4 0 8.4" /></svg>
  ),
  piezo: () => (
    <svg {...base}><path d="M1.5 8h2.5l1.5-4 2.5 8 1.5-4h5.5" /></svg>
  ),
  pir: () => (
    <svg {...base}><circle cx="8" cy="4" r="1.6" /><path d="M8 6v4.5M5.5 8h5M8 10.5L6 14M8 10.5L10 14" /><path d="M2 5.5c-.5 1 -.5 3 0 4M14 5.5c.5 1 .5 3 0 4" /></svg>
  ),
  emetteur_ir: () => (
    <svg {...base}><path d="M3 6.5h4.5l3-3v9l-3-3H3z" /><path d="M12 5.5c1 1 1 4 0 5M13.8 4c1.8 1.9 1.8 6 0 8" /></svg>
  ),
  module: () => (
    <svg {...base}><rect x="4" y="4" width="8" height="8" rx="1" /><path d="M6.5 1.5v2.5M9.5 1.5v2.5M6.5 12v2.5M9.5 12v2.5M1.5 6.5h2.5M1.5 9.5h2.5M12 6.5h2.5M12 9.5h2.5" /></svg>
  ),
  module2: () => (
    <svg {...base}><rect x="2.5" y="3.5" width="11" height="9" rx="1" /><circle cx="5.5" cy="8" r="1.2" /><circle cx="10.5" cy="8" r="1.2" /></svg>
  ),
  micro_module: () => (
    <svg {...base}><rect x="5.5" y="1.5" width="5" height="8" rx="2.5" /><path d="M3 7.5a5 5 0 0010 0M8 12.5v2" /></svg>
  ),
  hall: () => (
    <svg {...base}><path d="M4 2.5v6.5a4 4 0 008 0V2.5" /><path d="M4 2.5h2.5M9.5 2.5H12" /></svg>
  ),
  inconnu: () => (
    <svg {...base}><path d="M6 6a2 2 0 113 1.7c-.7.4-1 .9-1 1.8" /><path d="M8 12.2v.3" /></svg>
  ),
};
