interface Props {
  /** Pourcentage 0-100. */
  percent: number;
  size?: number;
}

/** Anneau de progression (2026-11-06) : un cercle de circonférence 100
 * (rayon 15.9155), le trait plein représente le pourcentage. */
export function ProgressRing({ percent, size = 20 }: Props) {
  const pct = Math.max(0, Math.min(100, percent));
  return (
    <svg width={size} height={size} viewBox="0 0 36 36" className="progress-ring" role="progressbar" aria-valuenow={pct} aria-valuemin={0} aria-valuemax={100}>
      <circle cx="18" cy="18" r="15.9155" className="progress-ring-bg" />
      <circle
        cx="18"
        cy="18"
        r="15.9155"
        className="progress-ring-fg"
        strokeDasharray={`${pct} 100`}
        transform="rotate(-90 18 18)"
      />
    </svg>
  );
}
