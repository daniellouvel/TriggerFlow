import type { Edge } from "@xyflow/react";
import type { ProgramFile, ProgramPlug } from "./program.ts";
import { flowToProgram, type BlockNode } from "./graphAdapter.ts";
import type { FlashTable } from "./flashLibrary.ts";
import type { ValveTable } from "./valveTable.ts";
import { clampDutyToServo, type ServoType } from "./servoLibrary.ts";

/**
 * Programme tel qu'il est envoyé au contrôleur et enregistré : le graphe du
 * canevas, plus ce que le firmware ne peut pas retrouver seul.
 *
 * Délai calculé : « flash » désigne la sortie dont le retard est retranché
 * du délai. L'éditeur le résout ici en "flash_latency", en microsecondes
 * (le firmware l'ajoute à "correction", tf_program_compiler.c). Un flash
 * donne son retard mesuré, déjà en µs ; une électrovanne donne son temps de
 * réponse, tenu en millisecondes dans la table des vannes.
 *
 * Corrigé le 2026-11-12 : le temps de la vanne partait tel quel, donc 12 ms
 * étaient comptés comme 12 µs. Sorti de App.tsx le même jour pour être
 * testé (tests/buildProgram.test.ts).
 */
export function buildProgram(
  name: string,
  nodes: BlockNode[],
  edges: Edge[],
  flashes: FlashTable,
  valves: ValveTable,
  plugs: ProgramPlug[] = [],
  servos: ServoType[] = [],
): ProgramFile {
  const program = flowToProgram(name, nodes, edges);
  program.nodes = program.nodes.map((n) => {
    /* Servo (2026-11-18) : le rapport cyclique est borné à la plage du type choisi
     * avant l'envoi. Le type lui-même n'est jamais envoyé à la carte (champ ignoré par le firmware). */
    if (n.type === "PWM") {
      const servo = servos.find((s) => s.id === String(n.params.servo ?? ""));
      if (!servo || typeof n.params.duty !== "number") return n;
      return { ...n, params: { ...n.params, duty: clampDutyToServo(servo, n.params.duty) } };
    }
    /* Temps de réponse (2026-11-12) : la carte avance la commande de ce temps
     * et attend autant avant de continuer, pour que l'ouverture tombe à
     * l'heure programmée. Vanne : table des vannes ; flash : table des flashs. */
    if (n.type === "VALVE" || n.type === "FLASH_TRIGGER") {
      /* Seule la table compte : une valeur ancienne gardée sur le bloc (fichier
       * ouvert, réglage précédent) ne doit jamais partir vers la carte (2026-11-12). */
      const { latency_us: _stale, ...params } = n.params;
      const ch = String(params.channel ?? "");
      const latencyUs = n.type === "VALVE" ? (valves[ch] ? Math.round(valves[ch].openMs * 1000) : 0) : (flashes[ch]?.latencyUs ?? 0);
      return latencyUs > 0 ? { ...n, params: { ...params, latency_us: latencyUs } } : { ...n, params };
    }
    if (n.type !== "DELAY_CALC") return n;
    const out = String(n.params.flash ?? "none");
    let latency = 0;
    if (out !== "none") {
      if (flashes[out]) latency = flashes[out].latencyUs;
      else if (valves[out]) latency = Math.round(valves[out].openMs * 1000);
    }
    return { ...n, params: { ...n.params, flash_latency: latency } };
  });
  if (Object.keys(flashes).length > 0) program.flashes = flashes;
  if (Object.keys(valves).length > 0) program.valves = valves;
  /* Table des prises (2026-11-13) : nom, adresse et état au STOP, pour que le fichier
   * du programme porte les prises, et que la carte sache quoi faire au STOP. */
  if (plugs.length > 0) program.plugs = plugs;
  /* Configuration des servos (2026-11-18) : embarquée pour qu'un autre poste la retrouve. Ignorée par le firmware. */
  if (servos.length > 0) program.servos = servos;
  return program;
}
