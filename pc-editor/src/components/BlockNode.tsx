import { Handle, Position, type NodeProps } from "@xyflow/react";
import { BLOCK_BY_TYPE, CATEGORY_COLOR_VAR, CATEGORY_LABEL_KEY, type BlockDescriptor } from "../model/blocks";
import { t } from "../i18n";
import type { BlockNode as BlockNodeType } from "../model/graphAdapter";

export type BlockNodeExtra = {
  incomingCount?: number;
  unreachable?: boolean;
  illegalCycle?: boolean;
  /** Pastille verte persistante -- ce bloc précis a été traversé au
   * moins une fois depuis le dernier START (événement "node_exec" de
   * GET_LOG, identifié par node_index, pas par canal -- voir App.tsx et
   * tf_event_log.h). Reste allumée jusqu'au prochain démarrage, comme
   * une trace de progression. */
  executed?: boolean;
  onAddBranch?: (nodeId: string, port: string) => void;
};

/**
 * Rendu d'un nœud sur le canevas. Orientation verticale (entrée en haut,
 * sortie(s) en bas) -- préférence explicite de l'utilisateur, les branches
 * parallèles doivent descendre en colonnes côte à côte, pas en voies
 * horizontales (voir la maquette docs/mockups pour le contre-exemple
 * horizontal à ne pas reproduire).
 *
 * Chaque port de sortie porte un petit bouton "+" qui crée une nouvelle
 * branche parallèle directement depuis ce port -- l'ajout d'une branche
 * doit être une action visible, pas seulement une capacité du format JSON.
 */
export function BlockNode({ id, data, selected }: NodeProps<BlockNodeType> & { data: BlockNodeType["data"] & BlockNodeExtra }) {
  const descriptor = BLOCK_BY_TYPE[data.blockType];
  if (!descriptor) return null;

  const colorVar = `var(${CATEGORY_COLOR_VAR[descriptor.category]})`;
  const outPorts = descriptor.outPorts ?? (descriptor.outs > 0 ? ["out"] : []);
  const isJoin = (data.incomingCount ?? 0) > 1;

  const sub = summarize(descriptor, data.params);

  return (
    <div
      className={`block-node ${selected ? "selected" : ""} ${data.unreachable ? "unreachable" : ""} ${data.illegalCycle ? "illegal-cycle" : ""}`}
    >
      <div className="block-node-bar" style={{ background: colorVar }} />
      {data.executed && <div className="block-node-executed-dot" />}
      {descriptor.ins > 0 && (
        <Handle type="target" position={Position.Top} id="in" className="block-handle" style={{ borderColor: colorVar }} />
      )}
      <div className="block-node-body">
        <div className="block-node-cat" style={{ color: colorVar }}>
          {t(CATEGORY_LABEL_KEY[descriptor.category])}
          {isJoin && <span className="join-badge" title={t("graph.join_hint", { count: data.incomingCount ?? 0 })}>⋈</span>}
        </div>
        <div className="block-node-title">{t(descriptor.labelKey)}</div>
        {sub && <div className="block-node-sub mono">{sub}</div>}
      </div>
      {outPorts.map((port, i) => (
        <div
          key={port}
          className="block-node-out"
          style={{ left: outPorts.length > 1 ? `${((i + 1) / (outPorts.length + 1)) * 100}%` : "50%" }}
        >
          <Handle type="source" position={Position.Bottom} id={port} className="block-handle" style={{ borderColor: colorVar, position: "relative", left: 0, top: 0, transform: "none" }} />
          {port !== "out" && <span className="port-label mono">{port}</span>}
          <button
            type="button"
            className="add-branch-btn"
            title={t("action.add_branch")}
            onClick={(e) => {
              e.stopPropagation();
              data.onAddBranch?.(id, port);
            }}
          >
            +
          </button>
        </div>
      ))}
    </div>
  );
}

function summarize(_descriptor: BlockDescriptor, params: Record<string, unknown>): string {
  if ("duration" in params && "unit" in params) {
    return `${params.duration} ${params.unit}`;
  }
  if ("channel" in params) {
    const state = "state" in params ? ` · ${String(params.state).toUpperCase()}` : "";
    return `${params.channel}${state}`;
  }
  return "";
}
