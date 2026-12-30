import type { Edge } from "@xyflow/react";
import type { BlockNode } from "./graphAdapter";
import { BLOCK_BY_TYPE } from "./blocks.ts";

/**
 * Validation de graphe à l'édition (docs/05-format-programme.md §5.4,
 * docs/06-moteur-de-blocs.md §6.1) :
 *  - tout nœud non atteignable depuis START est un programme mal formé ;
 *  - un cycle n'est légitime que s'il passe par un bloc LOOP ou COUNTER
 *    (boucle explicite) -- un cycle accidentel entre blocs de flux normal
 *    est signalé séparément ;
 *  - un bloc consommateur de valeur (Si/Comparer/Logique/Non, 2026-09-17,
 *    fils unifiés 2026-09-18) dont une source câblée n'est même pas
 *    atteignable par le flux de contrôle ne l'exécutera jamais -- signalé
 *    à part, en avertissement non bloquant (le firmware ne vérifie pas
 *    l'ordre producteur/consommateur, voir CLAUDE.md).
 */
/** Nombre maximal de blocs d'un programme, miroir de TF_MAX_NODES côté
 * firmware (scheduler.h, TF_COMPILE_MAX_NODES l'y suit). Décidé le
 * 2026-11-01 de rester à 32 ; passer à 64 est possible (voir le
 * commentaire de TF_COMPILE_MAX_NODES dans tf_program_compiler.h). Au-delà,
 * le firmware refuse l'envoi -- l'éditeur prévient avant. */
export const MAX_PROGRAM_BLOCKS = 32;

export interface ValidationResult {
  unreachable: Set<string>;
  illegalCycle: Set<string>;
  valueSourceUnreachable: Set<string>;
  /** Blocs dont une durée affichée est négative ou dépasse MAX_WAIT_US :
   * le firmware refuse le programme (TF_COMPILE_BAD_DURATION). */
  durationOutOfRange: Set<string>;
  /** Blocs Prise connectée d'un programme en mode tir (Départ, shoot_mode "on",
   * 2026-12-03). Pas une erreur : la carte coupe le Wi-Fi après l'envoi des
   * commandes de prise du début, et garde celles du tir pour la fin. Signalé
   * pour que le retard d'une commande placée pendant le tir ne surprenne pas. */
  shootModePlug: Set<string>;
  /** Départ en mode tir dont la durée maximale n'est pas un entier de 0 à 1440
   * minutes : le firmware refuse le programme (TF_COMPILE_BAD_SHOOT_MODE). */
  shootMaxInvalid: Set<string>;
  /** Boucles dont le nombre d'itérations n'est pas un entier de 0 à
   * MAX_LOOP_COUNT : le firmware refuse le programme (TF_COMPILE_BAD_LOOP_COUNT). */
  loopCountInvalid: Set<string>;
}

/** Durée maximale d'un délai, d'une attente ou d'une impulsion : 30 minutes,
 * miroir de TF_MAX_WAIT_US (firmware/protocol/include/tf_program_compiler.h). */
export const MAX_WAIT_US = 1_800_000_000;

/** Itérations maximales d'une Boucle, miroir de TF_LOOP_MAX_COUNT
 * (firmware/protocol/include/tf_program_compiler.h). */
export const MAX_LOOP_COUNT = 65534;

const UNIT_TO_US: Record<string, number> = { us: 1, ms: 1000, s: 1_000_000 };

/** Durée d'un bloc en microsecondes, comme le firmware la calcule
 * (unité absente ou inconnue : microsecondes). null si le bloc n'a pas de
 * durée ou si elle n'est pas un nombre. */
export function durationMicros(params: Record<string, unknown>): number | null {
  if (params.duration === undefined || params.duration === "") return null;
  const value = Number(params.duration);
  if (!Number.isFinite(value)) return null;
  return value * (UNIT_TO_US[String(params.unit)] ?? 1);
}

/* COUNTER était ici aussi jusqu'au 2026-09-18 -- doublon pur de LOOP,
 * supprimé du catalogue. Reste un Set plutôt qu'une comparaison directe :
 * c'est la notion "bloc qui peut légitimement boucler" (counting_gate
 * côté firmware), pas un type particulier. */
const LOOP_BLOCK_TYPES = new Set(["LOOP"]);

function findCycles(nodes: BlockNode[], edges: Edge[]): Set<string>[] {
  const adjacency = new Map<string, string[]>();
  for (const e of edges) {
    if (!adjacency.has(e.source)) adjacency.set(e.source, []);
    adjacency.get(e.source)!.push(e.target);
  }

  const cycles: Set<string>[] = [];
  const visited = new Set<string>();
  const stack: string[] = [];
  const onStack = new Set<string>();

  function dfs(nodeId: string) {
    visited.add(nodeId);
    stack.push(nodeId);
    onStack.add(nodeId);
    for (const next of adjacency.get(nodeId) ?? []) {
      if (onStack.has(next)) {
        const idx = stack.indexOf(next);
        cycles.push(new Set(stack.slice(idx)));
      } else if (!visited.has(next)) {
        dfs(next);
      }
    }
    stack.pop();
    onStack.delete(nodeId);
  }

  for (const n of nodes) {
    if (!visited.has(n.id)) dfs(n.id);
  }
  return cycles;
}

export function validateGraph(nodes: BlockNode[], edges: Edge[]): ValidationResult {
  /* Racines de l'atteignabilité (2026-09-18, refonte "schéma logique") :
   * tout bloc sans port d'entrée est une source de flux, pas seulement
   * Départ. INPUT (§11.2) en est le premier exemple -- une entrée
   * physique n'a pas besoin d'être câblée depuis Départ pour être
   * "vivante", elle EST l'entrée. Généralisé depuis `ins === 0` plutôt
   * que codé en dur sur "START", pour ne pas avoir à revenir ici chaque
   * fois qu'un nouveau bloc-source apparaît. */
  const roots = nodes.filter((n) => (BLOCK_BY_TYPE[n.data.blockType]?.ins ?? 1) === 0);
  const reached = new Set<string>();
  const queue: string[] = [];
  for (const root of roots) {
    reached.add(root.id);
    queue.push(root.id);
  }
  while (queue.length) {
    const current = queue.shift()!;
    for (const e of edges) {
      if (e.source === current && !reached.has(e.target)) {
        reached.add(e.target);
        queue.push(e.target);
      }
    }
  }
  const unreachable = new Set(nodes.filter((n) => !reached.has(n.id)).map((n) => n.id));

  const illegalCycle = new Set<string>();
  for (const cycle of findCycles(nodes, edges)) {
    const hasLoopBlock = [...cycle].some((id) => {
      const n = nodes.find((nn) => nn.id === id);
      return n && LOOP_BLOCK_TYPES.has(n.data.blockType);
    });
    if (!hasLoopBlock) {
      cycle.forEach((id) => illegalCycle.add(id));
    }
  }

  /* Bloc consommateur de valeur (2026-09-17, fils unifiés 2026-09-18):
   * avertissement non bloquant, pas une erreur dure -- le compilateur
   * ne vérifie pas non plus l'ordre producteur/consommateur (voir
   * CLAUDE.md). Ne capture que le cas simple et sans ambiguïté : une
   * des sources câblées sur l'entrée du bloc n'est jamais atteinte par
   * le flux de contrôle, donc sa valeur ne peut jamais être que le 0
   * par défaut. */
  const valueSourceUnreachable = new Set<string>();
  for (const e of edges) {
    const targetDescriptor = BLOCK_BY_TYPE[nodes.find((n) => n.id === e.target)?.data.blockType ?? ""];
    if (targetDescriptor?.valueIns && unreachable.has(e.source)) {
      valueSourceUnreachable.add(e.target);
    }
  }

  /* Seulement si le champ durée est visible : une Vanne en "on" garde un
   * "duration" dans ses paramètres, sans effet. Le firmware le lit quand
   * même, donc une valeur hors limite y serait refusée aussi -- mais
   * l'utilisateur ne peut pas la voir ; les valeurs par défaut sont dans
   * les limites. */
  const durationOutOfRange = new Set<string>();
  for (const n of nodes) {
    const field = BLOCK_BY_TYPE[n.data.blockType]?.fields.find((f) => f.kind === "duration");
    if (!field || (field.showIf && !field.showIf(n.data.params))) continue;
    const us = durationMicros(n.data.params);
    if (us !== null && (us < 0 || us > MAX_WAIT_US)) durationOutOfRange.add(n.id);
  }

  const shootModePlug = new Set<string>();
  if (nodes.some((n) => n.data.blockType === "START" && n.data.params.shoot_mode === "on")) {
    for (const n of nodes) {
      if (n.data.blockType === "SMART_PLUG") shootModePlug.add(n.id);
    }
  }

  const shootMaxInvalid = new Set<string>();
  for (const n of nodes) {
    if (n.data.blockType !== "START" || n.data.params.shoot_max_min === undefined) continue;
    const v = Number(n.data.params.shoot_max_min);
    if (!Number.isInteger(v) || v < 0 || v > 1440) shootMaxInvalid.add(n.id);
  }

  const loopCountInvalid = new Set<string>();
  for (const n of nodes) {
    if (n.data.blockType !== "LOOP" || n.data.params.count === undefined) continue;
    const v = Number(n.data.params.count);
    if (!Number.isInteger(v) || v < 0 || v > MAX_LOOP_COUNT) loopCountInvalid.add(n.id);
  }

  return { unreachable, illegalCycle, valueSourceUnreachable, durationOutOfRange, shootModePlug, shootMaxInvalid, loopCountInvalid };
}
