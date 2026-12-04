import { Handle, Position, type NodeProps } from "@xyflow/react";
import { BLOCK_BY_TYPE, CATEGORY_COLOR_VAR, CATEGORY_LABEL_KEY, type BlockDescriptor } from "../model/blocks";
import { type BlockNode as BlockNodeType } from "../model/graphAdapter";
import { BLOCK_ICON } from "../model/blockIcons";
import { blockColorHex } from "../model/blockColors";
import { t } from "../i18n";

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
  /** Une source de valeur câblée sur l'entrée d'un bloc consommateur
   * (Si/Comparer/Logique/Non) n'est jamais atteinte par le flux de
   * contrôle -- avertissement non bloquant (validate.ts). */
  valueSourceUnreachable?: boolean;
  /** Ce nœud précis est celui que le dernier UPLOAD_PROGRAM refusé a
   * désigné (reply.node_index, App.tsx) -- erreur bloquante. */
  compileError?: boolean;
  /** Classe du bloc d'après le contrôleur (GET_PLAN, firmware 0.3.12) :
   * "static" = date fixe après une référence, "event" = attend un front
   * d'entrée, "dynamic" = décidé à l'exécution. Absente sans réponse de la carte. */
  planClass?: string;
  planOffsetUs?: number;
  planArmable?: boolean;
  onAddBranch?: (nodeId: string, port: string) => void;
  /** Clic droit sur le "+" : menu de choix du bloc à ajouter (2026-11-06). */
  onAddBranchMenu?: (nodeId: string, port: string, x: number, y: number) => void;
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
  /* Type de bloc inconnu (2026-09-18) : arrive quand un programme
   * référence un type retiré depuis (ex. TIMER/WAIT, retirés le
   * 2026-09-17) ou jamais reconnu par cet éditeur. Rendre `null` ici le
   * rendait complètement invisible -- toujours présent dans `nodes` (et
   * donc toujours compté par validateGraph comme "inaccessible"), mais
   * impossible à voir ou sélectionner pour le supprimer. Un placeholder
   * visible et sélectionnable, même minimal, permet à l'utilisateur de
   * s'en débarrasser depuis l'interface plutôt que de devoir éditer le
   * JSON à la main. */
  if (!descriptor) {
    return (
      <div className={`block-node unknown-block-type ${selected ? "selected" : ""}`}>
        <div className="block-node-bar" style={{ background: "var(--cat-output)" }} />
        <Handle type="target" position={Position.Top} id="in" className="block-handle" />
        <div className="block-node-body">
          <div className="block-node-cat" style={{ color: "var(--cat-output)" }}>
            {t("graph.unknown_block_type")}
          </div>
          <div className="block-node-title mono">{data.blockType}</div>
        </div>
        <Handle type="source" position={Position.Bottom} id="out" className="block-handle" />
      </div>
    );
  }

  const colorVar = `var(${CATEGORY_COLOR_VAR[descriptor.category]})`;
  /* Couleur de repérage choisie par l'utilisateur (présentation seule) :
   * remplace la couleur de catégorie sur la barre et le contour du bloc. */
  const userColor = blockColorHex(data.ui?.color);
  const userLabel = data.ui?.label?.trim() ? data.ui.label.trim() : undefined;
  const outPorts = descriptor.outPorts ?? (descriptor.outs > 0 ? ["out"] : []);
  const isJoin = (data.incomingCount ?? 0) > 1;

  const sub = summarize(descriptor, data.params);
  const planBadge = planBadgeFor(data);

  const stateTitle = data.compileError
    ? t("graph.compile_error_hint")
    : data.valueSourceUnreachable
      ? t("graph.value_source_unreachable_hint")
      : undefined;

  return (
    <div
      className={`block-node ${outPorts.some((p) => p !== "out") ? "has-named-ports" : ""} ${selected ? "selected" : ""} ${data.unreachable ? "unreachable" : ""}${data.illegalCycle ? "illegal-cycle" : ""} ${data.compileError ? "compile-error" : ""} ${data.valueSourceUnreachable ? "value-source-unreachable" : ""}`}
      title={stateTitle}
      style={
        userColor
          ? {
              borderColor: userColor,
              borderWidth: 2,
              background: `color-mix(in srgb, ${userColor} 22%, var(--surface))`,
            }
          : undefined
      }
    >
      <div
        className="block-node-bar"
        style={userColor ? { background: userColor, width: 10, borderRadius: "5px 0 0 5px" } : { background: colorVar }}
      />
      {data.executed && <div className="block-node-executed-dot" />}
      {planBadge && (
        <div className={`block-node-plan plan-${data.planClass}`} title={planBadge.title}>
          {planBadge.label}
        </div>
      )}
      {descriptor.valuePortNames ? (
        descriptor.valuePortNames.map((port, i) => (
          <div
            key={port}
            className="block-node-in"
            style={{ left: `${((i + 1) / (descriptor.valuePortNames!.length + 1)) * 100}%` }}
          >
            <Handle
              type="target"
              position={Position.Top}
              id={port}
              className="block-handle"
              style={{ borderColor: colorVar, position: "relative", left: 0, top: 0, transform: "none" }}
            />
            <span className="port-label mono">{port}</span>
          </div>
        ))
      ) : (
        descriptor.ins > 0 && (
          <Handle type="target" position={Position.Top} id="in" className="block-handle" style={{ borderColor: colorVar }} />
        )
      )}
      <div className="block-node-body">
        <div className="block-node-cat" style={{ color: colorVar }}>
          {t(CATEGORY_LABEL_KEY[descriptor.category])}
          {isJoin && <span className="join-badge" title={t(descriptor.joinRace ? "graph.join_hint_race" : "graph.join_hint", { count: data.incomingCount ?? 0 })}>⋈</span>}
        </div>
        <div className="block-node-title"><span className="block-node-icon" aria-hidden="true">{BLOCK_ICON[descriptor.typeName] ?? "•"}</span>{userLabel ?? t(descriptor.labelKey)}</div>
        {userLabel && <div className="block-node-type faint">{t(descriptor.labelKey)}</div>}
        {sub && <div className="block-node-sub mono">{sub}</div>}
      </div>
      {outPorts.map((port, i) => (
        <div
          key={port}
          className="block-node-out"
          style={{ left: outPorts.length > 1 ? `${((i + 1) / (outPorts.length + 1)) * 100}%` : "50%" }}
        >
          <Handle type="source" position={Position.Bottom} id={port} className="block-handle" style={{ borderColor: colorVar, position: "relative", left: 0, top: 0, transform: "none" }} />
          <button
            type="button"
            className="add-branch-btn"
            title={`${t("action.add_branch")} (clic gauche : Délai ; clic droit : choisir le bloc)`}
            onClick={(e) => {
              e.stopPropagation();
              data.onAddBranch?.(id, port);
            }}
            onContextMenu={(e) => {
              e.preventDefault();
              e.stopPropagation();
              data.onAddBranchMenu?.(id, port, e.clientX, e.clientY);
            }}
          >
            +
          </button>
        </div>
      ))}
      {/* Étiquettes des sorties nommées (true/false, measured/timeout) : à
       * l'intérieur du bloc, au-dessus de leur poignée (2026-11-06). */}
      {outPorts.map((port, i) =>
        port !== "out" ? (
          <span
            key={`tag-${port}`}
            className="block-port-tag mono"
            style={{ left: `${((i + 1) / (outPorts.length + 1)) * 100}%` }}
          >
            {port}
          </span>
        ) : null,
      )}
    </div>
  );
}

/** Pastille « plan » (GET_PLAN) : texte court et infobulle, ou null sans réponse de la carte. */
function planBadgeFor(data: BlockNodeExtra): { label: string; title: string } | null {
  if (data.planClass !== "static" && data.planClass !== "event" && data.planClass !== "dynamic") {
    return null;
  }
  const armable = data.planArmable ? ` ${t("graph.plan_armable")}` : "";
  const title =
    data.planClass === "static"
      ? t("graph.plan_static_hint", { offset: data.planOffsetUs ?? 0 })
      : data.planClass === "event"
        ? t("graph.plan_event_hint")
        : t("graph.plan_dynamic_hint");
  return { label: t(`graph.plan_${data.planClass}`), title: title + armable };
}

function summarize(descriptor: BlockDescriptor, params: Record<string, unknown>): string {
  if (descriptor.typeName === "MERGE") {
    return "≥ 1";
  }
  if (descriptor.typeName === "LOGIC") {
    return String(params.formula ?? "");
  }
  if (descriptor.typeName === "VARIABLE") {
    return params.mode === "constant" ? `= ${params.value}` : String(params.channel ?? "");
  }
  if (descriptor.typeName === "CHRONO") {
    const a = params.front === "falling" ? "↓" : "↑";
    const b = params.front2 === "falling" ? "↓" : "↑";
    return `${params.channel} ${a} → ${params.channel2} ${b}`;
  }
  if (descriptor.typeName === "DELAY_CALC") {
    const motion = params.motion === "fall" ? t("field.motion.fall_short") : t("field.motion.constant_short");
    const flash = params.flash && params.flash !== "none" ? ` · ${params.flash}` : "";
    return `${params.distance} mm · ${motion}${flash}`;
  }
  if (descriptor.typeName === "DELAY" && params.live === "on") {
    return `${params.duration} ${params.unit} · ±`;
  }
  if (descriptor.typeName === "INPUT") {
    const arrow = params.front === "falling" ? "↓" : "↑";
    return `${params.channel} ${arrow}`;
  }
  /* Prise connectée (2026-11-13) : même repère qu'une Vanne -- le nom de la prise,
   * puis l'action en majuscules (ON / OFF). Sans prise choisie, un tiret. */
  if (descriptor.typeName === "SMART_PLUG") {
    const plug = String(params.plug ?? "").trim() || "—";
    return `${plug} · ${params.action === "on" ? "ON" : "OFF"}`;
  }
  /* Impulsion (2026-09-18) : les 4 sorties à niveau maintenu ont
   * toujours duration/unit dans leurs params (même hors mode impulsion,
   * pour que le champ ait une valeur par défaut sûre dès l'apparition
   * du champ) -- il faut donc vérifier "channel" avant le repli
   * générique "duration"/"unit" ci-dessous, sinon ces 4 blocs
   * afficheraient toujours leur durée au lieu de leur canal/état. */
  if ("channel" in params) {
    const state =
      "state" in params
        ? params.state === "pulse"
          ? ` · ${t("field.state.pulse").toUpperCase()} ${params.duration ?? 100}${params.unit ?? "ms"}`
          : ` · ${String(params.state).toUpperCase()}`
        : "";
    return `${params.channel}${state}`;
  }
  if ("duration" in params && "unit" in params) {
    return `${params.duration} ${params.unit}`;
  }
  return "";
}
