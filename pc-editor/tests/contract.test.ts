// Contrat éditeur <-> firmware. Deux vérifications :
//  1. le catalogue de blocs de l'éditeur (model/blocks.ts) correspond ligne
//     par ligne au registre du firmware (engine/src/block_registry.c) ;
//  2. les programmes que l'éditeur produit sont acceptés par le vrai
//     compilateur du firmware, construit ici avec gcc (tools/tf_validate.c).
// La seconde est sautée si gcc n'est pas installé. `npm test`.
import { test } from "node:test";
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { BLOCKS, BLOCK_BY_TYPE } from "../src/model/blocks.ts";
import { TWO_VALVE_EXAMPLE, NEW_PROGRAM_FILE } from "../src/model/exampleProgram.ts";
import { MAX_LOOP_COUNT, MAX_PROGRAM_BLOCKS, MAX_WAIT_US } from "../src/model/validate.ts";
import { TF_MAX_VALUE_INPUTS } from "../src/model/graphAdapter.ts";

const FIRMWARE = fileURLToPath(new URL("../../firmware/", import.meta.url));

type FirmwareBlock = {
  ins: number;
  outs: number;
  ports: string[];
  joinCapable: boolean;
  valueIns: number;
  producesValue: boolean;
  joinRace: boolean;
  valuePorts: string[];
};

/** Lit le tableau REGISTRY[] de block_registry.c. */
function readRegistry(): Map<string, FirmwareBlock> {
  const source = readFileSync(join(FIRMWARE, "engine/src/block_registry.c"), "utf8");
  const names = (list: string) => [...list.matchAll(/"(\w+)"/g)].map((m) => m[1]);
  const row =
    /\{\s*"(\w+)",\s*exec_\w+,\s*(\d),\s*(\d),\s*\{([^}]*)\},\s*(true|false),\s*(true|false),\s*(-?\d),\s*(true|false),\s*(true|false)\s*,\s*\{([^}]*)\}\s*\}/g;
  const registry = new Map<string, FirmwareBlock>();
  for (const m of source.matchAll(row)) {
    registry.set(m[1], {
      ins: Number(m[2]),
      outs: Number(m[3]),
      ports: names(m[4]),
      joinCapable: m[5] === "true",
      valueIns: Number(m[7]),
      producesValue: m[8] === "true",
      joinRace: m[9] === "true",
      valuePorts: names(m[10]),
    });
  }
  return registry;
}

test("catalogue de blocs : identique au registre du firmware", () => {
  const registry = readRegistry();
  assert.ok(registry.size >= 15, `seulement ${registry.size} blocs lus dans block_registry.c : l'extraction ne marche plus`);

  for (const block of BLOCKS) {
    const fw = registry.get(block.typeName);
    assert.ok(fw, `${block.typeName} : absent du firmware`);
    assert.equal(block.ins, fw.ins, `${block.typeName} : ins`);
    assert.equal(block.outs, fw.outs, `${block.typeName} : outs`);
    assert.deepEqual(block.outPorts ?? (block.outs === 1 ? ["out"] : []), fw.ports, `${block.typeName} : ports de sortie`);
    assert.equal(block.joinCapable ?? false, fw.joinCapable, `${block.typeName} : joinCapable`);
    assert.equal(block.valueIns ?? 0, fw.valueIns, `${block.typeName} : valueIns`);
    assert.equal(block.valueOut ?? false, fw.producesValue, `${block.typeName} : valueOut`);
    assert.equal(block.joinRace ?? false, fw.joinRace, `${block.typeName} : joinRace`);
    assert.deepEqual(block.valuePortNames ?? [], fw.valuePorts, `${block.typeName} : ports de valeur`);
  }
});

test("limites : mêmes valeurs que les constantes du firmware", () => {
  const define = (file: string, name: string) => {
    const m = readFileSync(join(FIRMWARE, file), "utf8").match(new RegExp(`#define\\s+${name}\\s+(\\d+)`));
    assert.ok(m, `${name} introuvable dans ${file}`);
    return Number(m[1]);
  };
  assert.equal(MAX_PROGRAM_BLOCKS, define("engine/include/scheduler.h", "TF_MAX_NODES"));
  assert.equal(TF_MAX_VALUE_INPUTS, define("engine/include/scheduler.h", "TF_MAX_VALUE_INPUTS"));
  assert.equal(MAX_WAIT_US, define("protocol/include/tf_program_compiler.h", "TF_MAX_WAIT_US"));
  assert.equal(MAX_LOOP_COUNT, define("protocol/include/tf_program_compiler.h", "TF_LOOP_MAX_COUNT"));
});

/** Construit tf_validate une fois ; null si gcc manque. */
function buildValidator(): string | null {
  if (spawnSync("gcc", ["--version"]).status !== 0) return null;
  const exe = join(mkdtempSync(join(tmpdir(), "tf_validate_")), process.platform === "win32" ? "tf_validate.exe" : "tf_validate");
  const sources = [
    "engine/src/scheduler.c", "engine/src/block_registry.c", "engine/src/tf_event_log.c", "hal/mock/hal_mock.c",
    "protocol/src/tf_json.c", "protocol/src/tf_program_compiler.c", "tools/tf_validate.c",
  ].map((f) => join(FIRMWARE, f));
  const includes = ["engine/include", "hal/mock", "protocol/include"].flatMap((d) => ["-I", join(FIRMWARE, d)]);
  execFileSync("gcc", ["-std=c11", ...includes, ...sources, "-o", exe, "-lm"], { stdio: "pipe" });
  return exe;
}

const validator = buildValidator();
const compileWithFirmware = (program: unknown): { ok: boolean; output: string } => {
  const file = join(mkdtempSync(join(tmpdir(), "tf_prog_")), "program.json");
  writeFileSync(file, JSON.stringify(program));
  const run = spawnSync(validator!, [file], { encoding: "utf8" });
  return { ok: run.status === 0, output: run.stdout + run.stderr };
};

test("programmes d'exemple : acceptés par le compilateur du firmware", { skip: validator ? false : "gcc absent" }, () => {
  for (const program of [TWO_VALVE_EXAMPLE, NEW_PROGRAM_FILE]) {
    const result = compileWithFirmware(program);
    assert.ok(result.ok, `${program.name} : ${result.output}`);
  }
});

test("chaque bloc avec ses réglages par défaut : accepté par le compilateur du firmware", { skip: validator ? false : "gcc absent" }, () => {
  const connect = (from: number, port: string, to: number, toPort = "in") => ({ from: { node: from, port }, to: { node: to, port: toPort } });
  const withParams = (id: number, type: string) => ({ id, type, params: BLOCK_BY_TYPE[type].defaultParams, position: { x: 0, y: 0 } });

  for (const block of BLOCKS) {
    if (block.typeName === "START") continue;
    // Départ -> [source de valeur si le bloc en lit une] -> le bloc.
    const nodes = [withParams(1, "START")];
    const connections = [];
    let previous = 1;
    if (block.valueIns) {
      const source = block.typeName === "DELAY_CALC" ? "CHRONO" : "VARIABLE";
      nodes.push(withParams(2, source));
      connections.push(connect(1, "out", 2));
      previous = 2;
    }
    const id = previous + 1;
    // Une Prise connectée neuve n'a pas encore de prise : le firmware la refuse
    // (BAD_PLUG) à dessein. On teste donc ce bloc avec une adresse renseignée.
    const plugged = block.typeName === "SMART_PLUG" ? { ...BLOCK_BY_TYPE[block.typeName].defaultParams, plug: "Test", address: "192.168.4.50" } : null;
    nodes.push(plugged ? { ...withParams(id, block.typeName), params: plugged } : withParams(id, block.typeName));
    const fromPort = BLOCK_BY_TYPE[nodes[previous - 1].type].outPorts?.[0] ?? "out";
    connections.push(connect(previous, fromPort, id, block.valuePortNames?.[0] ?? "in"));

    const result = compileWithFirmware({ version: 1, name: block.typeName, nodes, connections });
    assert.ok(result.ok, `${block.typeName} : ${result.output}`);
  }
});

test("le compilateur du firmware refuse bien un programme faux", { skip: validator ? false : "gcc absent" }, () => {
  // Garde-fou du test lui-même : si tf_validate acceptait tout, les deux tests ci-dessus ne prouveraient rien.
  const result = compileWithFirmware({
    version: 1,
    name: "faux",
    nodes: [{ id: 1, type: "START", params: {} }, { id: 2, type: "DELAY", params: { duration: 2400, unit: "s" } }],
    connections: [{ from: { node: 1, port: "out" }, to: { node: 2, port: "in" } }],
  });
  assert.equal(result.ok, false);
  assert.match(result.output, /BAD_DURATION/);
});
