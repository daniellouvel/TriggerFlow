export type Point = { x: number; y: number };

/** Distance d'un point au segment [a,b] -- utilisé pour détecter au-dessus
 * de quelle liaison un bloc est déposé (insertion dans une liaison
 * existante, docs/06-moteur-de-blocs.md §6.1). */
export function distanceToSegment(p: Point, a: Point, b: Point): number {
  const dx = b.x - a.x;
  const dy = b.y - a.y;
  const lengthSq = dx * dx + dy * dy;
  const t = lengthSq === 0 ? 0 : Math.max(0, Math.min(1, ((p.x - a.x) * dx + (p.y - a.y) * dy) / lengthSq));
  const projX = a.x + t * dx;
  const projY = a.y + t * dy;
  return Math.hypot(p.x - projX, p.y - projY);
}
