/**
 * Traduction des refus du contrôleur (2026-11-12). Le firmware répond par
 * des messages anglais fixes (tf_program_compiler.c, tf_commands.c) : ce
 * sont des identifiants de machine, pas du texte à montrer tel quel. Ce
 * fichier associe chacun à une clé de traduction (src/i18n/fr.ts).
 *
 * Un message inconnu (firmware plus récent que l'éditeur) n'a pas de clé :
 * l'appelant l'affiche alors tel quel, plutôt que de le cacher.
 */
const KEY_BY_MESSAGE: Record<string, string> = {
  // tf_commands.c
  "malformed command": "fw.malformed_command",
  "missing cmd": "fw.malformed_command",
  "missing program": "fw.malformed_command",
  "no program loaded": "fw.no_program",
  "sequence active, stop it first": "fw.sequence_active",
  "program JSON too large to store": "fw.program_too_large",
  "command too large (program JSON limited to 8 KB)": "fw.program_too_large",
  "program too large for the reply buffer": "fw.program_too_large",
  "not running": "fw.not_running",
  "not paused": "fw.not_paused",
  "unknown channel": "fw.unknown_channel",
  "too many valves open": "fw.too_many_valves",
  "max must be a whole number from 0 to 6": "fw.valve_limit_value",
  "could not store the valve limit": "fw.valve_limit_store",
  "missing address/action": "fw.plug_manual_missing",
  "unknown plug": "fw.plug_manual_unknown",
  "action must be on or off": "fw.plug_manual_action",
  "unknown or unsupported command": "fw.unknown_command",
  "only a delay or a pulse can be trimmed": "fw.trim_refused",
  "unknown node": "fw.unknown_node",
  // tf_program_compiler.c
  "malformed JSON, too many tokens, or root is not an object": "fw.bad_program",
  'unsupported or missing program "version"': "fw.bad_version",
  'missing "nodes" array': "fw.bad_program",
  'missing "connections" array': "fw.bad_program",
  "node is not an object": "fw.bad_program",
  'node missing "id"': "fw.bad_program",
  'node missing "type"': "fw.bad_program",
  'connection missing "from"/"to"': "fw.bad_program",
  'connection endpoint missing "node"/"port"': "fw.bad_program",
  "program has more than 32 blocks (TF_MAX_NODES)": "fw.too_many_blocks",
  "duplicate node id": "fw.bad_program",
  "block type not compiled by this firmware build": "fw.unknown_block",
  "too many distinct channels in this program": "fw.too_many_channels",
  "duration must be between 0 and 30 minutes": "fw.bad_duration",
  'this block needs a "channel" param': "fw.missing_channel",
  'smart plug needs an "address" under 40 characters': "fw.bad_plug",
  "ssid must be 1 to 32 characters": "fw.wifi_ssid",
  "password must be 8 to 63 characters": "fw.wifi_password",
  "ip and mask must be IPv4 addresses": "fw.wifi_ip",
  "missing address/driver/settings": "fw.plug_config_missing",
  "unknown plug driver": "fw.plug_driver",
  "plug address refused": "fw.plug_address",
  "led setting must be true or false": "fw.plug_led",
  "default_state must be on, off or last": "fw.plug_default_state",
  "no plug setting to send": "fw.plug_nothing",
  "the plug did not answer": "fw.plug_no_answer",
  "plug table must be an array of at most 4 plugs": "fw.plug_table",
  "plug table entries must be objects": "fw.plug_table",
  "plug table: address must be an IP or a local name under 40 characters": "fw.plug_table_address",
  "plug table: stop must be none, on or off": "fw.plug_table_stop",
  "missing address": "fw.plug_missing_address",
  "could not store the Wi-Fi settings": "fw.wifi_store",
  "missing ssid/password": "fw.wifi_missing",
  'smart plug needs an "action" of on or off': "fw.bad_plug",
  'CHRONO needs a "channel2" param': "fw.missing_channel",
  'START "shoot_mode" must be on or off': "fw.bad_program",
  'START "shoot_max_min" must be a whole number of minutes from 0 to 1440': "fw.bad_shoot_max",
  'LOOP "count" must be a whole number from 0 to 65534': "fw.bad_loop_count",
  "unknown COMPARE operator": "fw.bad_program",
  'LOGIC requires a "formula" param': "fw.bad_formula",
  "malformed LOGIC formula": "fw.bad_formula",
  "connection references an unknown node id": "fw.bad_program",
  "unknown output port name for this block type": "fw.bad_port",
  "unknown value input port name for this block type": "fw.bad_port",
  "this output port already has a connection": "fw.port_taken",
  "too many outgoing connections from one node": "fw.too_many_outputs",
  "this block type doesn't produce a value": "fw.no_value_source",
  "this value input already has a connection": "fw.value_input_taken",
  "too many value inputs on this node": "fw.value_input_taken",
  "multiple incoming connections into a non-join block": "fw.illegal_join",
  "this block requires exactly one wired value input": "fw.value_input_missing",
  "this block requires at least one wired value input": "fw.value_input_missing",
  "DELAY_CALC must follow a CHRONO": "fw.delay_calc_needs_chrono",
  "program has no START node": "fw.no_start",
};

/** Clé de traduction d'un refus du contrôleur, ou null s'il est inconnu. */
export function deviceErrorKey(message: unknown): string | null {
  return typeof message === "string" ? KEY_BY_MESSAGE[message] ?? null : null;
}

/** Tous les messages connus, pour le test qui vérifie que le firmware ne
 * peut pas en émettre un qui manque ici. */
export const KNOWN_DEVICE_ERRORS = Object.keys(KEY_BY_MESSAGE);

/** Arrêts décidés par le contrôleur lui-même (GET_STATUS, champ "fault"). */
const KEY_BY_FAULT: Record<string, string> = {
  branches: "fw.fault.branches",
  loop: "fw.fault.loop",
};

export function deviceFaultKey(fault: unknown): string | null {
  return typeof fault === "string" ? KEY_BY_FAULT[fault] ?? null : null;
}
