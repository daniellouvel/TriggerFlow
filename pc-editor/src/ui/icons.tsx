/* Icônes des menus (2026-11-06) : traits de 1,5 px, 16 × 16, couleur du texte. */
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

export const IconNew = () => (
  <svg {...base}><path d="M4 1.5h5.5L13 5v9.5H4z" /><path d="M9.5 1.5V5H13" /><path d="M8.5 8v4M6.5 10h4" /></svg>
);
export const IconOpen = () => (
  <svg {...base}><path d="M1.5 4.5h4l1.5 1.5h7.5v7h-13z" /></svg>
);
export const IconSave = () => (
  <svg {...base}><path d="M2.5 2.5h9l2 2v9h-11z" /><path d="M5 2.5v3.5h5V2.5" /><path d="M5 13.5v-4h6v4" /></svg>
);
export const IconUndo = () => (
  <svg {...base}><path d="M5 4L2 7l3 3" /><path d="M2.5 7H9a4.5 4.5 0 010 9H7" /></svg>
);
export const IconRedo = () => (
  <svg {...base}><path d="M11 4l3 3-3 3" /><path d="M13.5 7H7a4.5 4.5 0 000 9h2" /></svg>
);
export const IconSettings = () => (
  <svg {...base}><circle cx="8" cy="8" r="2.2" /><path d="M8 1.5v2M8 12.5v2M1.5 8h2M12.5 8h2M3.4 3.4l1.4 1.4M11.2 11.2l1.4 1.4M3.4 12.6l1.4-1.4M11.2 4.8l1.4-1.4" /></svg>
);
export const IconSensor = () => (
  <svg {...base}><circle cx="8" cy="8" r="2.8" /><path d="M8 1.5v2M8 12.5v2M1.5 8h2M12.5 8h2" /></svg>
);

export const IconPlug = () => (
  <svg {...base}><path d="M5.5 1.5v3M10.5 1.5v3M4 4.5h8v3a4 4 0 01-8 0z" /><path d="M8 11.5v3" /></svg>
);
export const IconChip = () => (
  <svg {...base}><rect x="4" y="4" width="8" height="8" rx="1" /><path d="M6.5 1.5v2.5M9.5 1.5v2.5M6.5 12v2.5M9.5 12v2.5M1.5 6.5h2.5M1.5 9.5h2.5M12 6.5h2.5M12 9.5h2.5" /></svg>
);
export const IconFlash = () => (
  <svg {...base}><path d="M9 1.5L3.5 9h4l-1 5.5L12.5 7h-4z" /></svg>
);
export const IconInfo = () => (
  <svg {...base}><circle cx="8" cy="8" r="6.5" /><path d="M8 7.2v4" /><circle cx="8" cy="4.8" r="0.6" fill="currentColor" /></svg>
);
export const IconTrash = () => (
  <svg {...base}><path d="M2.5 4.5h11M6 4.5V2.5h4v2M4 4.5l.7 9h6.6l.7-9" /></svg>
);
