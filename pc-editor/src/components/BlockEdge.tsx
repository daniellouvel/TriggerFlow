import { BaseEdge, EdgeLabelRenderer, getBezierPath, type EdgeProps } from "@xyflow/react";

export type BlockEdgeData = { onDelete?: (edgeId: string) => void };

/**
 * Arête avec un bouton de suppression visible à mi-chemin -- symétrique du
 * bouton "+" sur les nœuds : supprimer une liaison doit être une action
 * visible sur le canevas, pas seulement "sélectionner puis appuyer sur une
 * touche" (docs/06-moteur-de-blocs.md §6.1).
 */
export function BlockEdge({
  id,
  sourceX,
  sourceY,
  targetX,
  targetY,
  sourcePosition,
  targetPosition,
  data,
  markerEnd,
}: EdgeProps & { data?: BlockEdgeData }) {
  const [path, labelX, labelY] = getBezierPath({
    sourceX,
    sourceY,
    sourcePosition,
    targetX,
    targetY,
    targetPosition,
  });

  return (
    <>
      <BaseEdge id={id} path={path} markerEnd={markerEnd} />
      <EdgeLabelRenderer>
        <button
          type="button"
          className="edge-delete-btn"
          style={{ transform: `translate(-50%, -50%) translate(${labelX}px, ${labelY}px)` }}
          onClick={(e) => {
            e.stopPropagation();
            data?.onDelete?.(id);
          }}
        >
          ×
        </button>
      </EdgeLabelRenderer>
    </>
  );
}
