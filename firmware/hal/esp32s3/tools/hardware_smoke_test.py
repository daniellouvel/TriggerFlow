"""
TriggerFlow -- protocole de test matériel réel (ESP32-S3-DevKitC-1, USB CDC natif)

But : aller au-delà de firmware/tests/run.sh (mock HAL, hôte) et vérifier des
comportements réels contre le vrai firmware flashé, en parlant le protocole
directement (bypass du navigateur/Web Serial -- même technique que celle
utilisée pour diagnostiquer les 3 bugs matériels du 2026-09-17).

Portée volontairement limitée à ce qui est observable SANS rien câblé sur les
GPIO (carte nue) : timing réel des DELAY, branches parallèles, boucle/
compteur, PAUSE/RESUME, arrêt -> état sûr, rejet de programme invalide,
DOWNLOAD_PROGRAM, GET_LOG (node_exec + événements matériels), GET_INPUTS,
SET_OUTPUT en mode manuel, VARIABLE + opérandes de valeur pour SI/LOGIQUE/NON
(constante, chaînage de portes, entrée non câblée rejetée -- 2026-09-17,
unifiés sur le câblage "in" ordinaire le 2026-09-18), Convergence (course).
Ne teste PAS : lecture d'entrée réelle (PHOTOGATE) faute de capteur
branché, précision d'oscilloscope (Phase 7). Exception : test_lost_edges
(compteurs "lost" de GET_STATUS) envoie de vrais fronts avec le générateur de
test (DevKit, GEN_PORT, sortie GPIO4 -> Entrée 1) ; sans lui il est SKIP.

Chaque test est une fonction test_XX(ser) -> None qui lève AssertionError en
cas d'échec ; le runner en bas du fichier les exécute dans l'ordre, affiche
PASS/FAIL par test, et un résumé final.

Usage :
  1. Fermer toute connexion Web Serial de l'éditeur PC vers la carte --
     un port COM ne peut avoir qu'un seul propriétaire (ce script échoue
     avec PermissionError sinon).
  2. Ajuster PORT ci-dessous (le port USB natif de la carte, PAS le port
     UART/CH343 utilisé pour le flashage -- voir CLAUDE.md pour les deux
     VID:PID).
  3. python hardware_smoke_test.py  (nécessite pyserial : pip install pyserial)

Piège vécu en écrivant ce script : ser.read(N) avec un timeout bloque
jusqu'à recevoir N octets OU jusqu'au timeout, même si une réponse plus
courte est déjà arrivée -- demander un N fixe trop grand (256) a fait
croire à un faux bug matériel de PAUSE/RESUME (chaque commande semblait
prendre ~500ms) alors que c'était juste ce script qui attendait bêtement
le timeout complet à chaque lecture. Lire `ser.in_waiting` (min 1) évite
le problème.
"""
import serial
import json
import time

PORT = "COM16"
# Port UART (CH343) de la DevKit qui fait tourner le générateur de test
# (docs/test_generator.md), sortie GPIO4 câblée sur l'Entrée 1 de la carte.
# Optionnel : sans lui, test_lost_edges est ignoré (SKIP), pas en échec.
GEN_PORT = "COM17"
GEN_PIN = 4
STX = 0x02
ETX = 0x03
FRAME_JSON = 0x01


def crc16_ccitt_false(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= (b << 8)
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def encode_frame(frame_type: int, payload: bytes) -> bytes:
    body = bytes([frame_type]) + payload
    crc = crc16_ccitt_false(body)
    return (bytes([STX]) + len(payload).to_bytes(2, "little") + body
            + crc.to_bytes(2, "little") + bytes([ETX]))


def send_cmd(ser, cmd_obj, timeout_s=3.0):
    # ensure_ascii=False : le parseur JSON du firmware ne décode pas les
    # échappements \uXXXX. « Entrée 1 » envoyé en "Entrée 1" devenait
    # la voie « Entru00e9e 1 », liée à aucune broche (2026-12-02).
    payload = json.dumps(cmd_obj, ensure_ascii=False).encode("utf-8")
    frame = encode_frame(FRAME_JSON, payload)
    ser.write(frame)
    ser.flush()
    deadline = time.time() + timeout_s
    buf = bytearray()
    while time.time() < deadline:
        try:
            # read() with a timeout blocks until it either gets the full
            # requested size or the timeout elapses -- asking for a fixed
            # 256 bytes made every call block for the full per-read
            # timeout even when a short reply had already arrived, adding
            # ~0.5s of pure test-harness latency to every single command.
            # Ask only for what's actually waiting (min 1) instead.
            chunk = ser.read(max(ser.in_waiting, 1))
        except serial.SerialException:
            time.sleep(0.05)
            continue
        if chunk:
            buf.extend(chunk)
            if STX in buf:
                start = buf.index(STX)
                if len(buf) >= start + 3:
                    length = int.from_bytes(buf[start + 1:start + 3], "little")
                    end = start + 3 + 1 + length + 2 + 1
                    if len(buf) >= end:
                        frame = buf[start:end]
                        payload_out = frame[4:4 + length]
                        return json.loads(payload_out.decode("utf-8"))
    return None


def cmd(ser, cmd_obj, timeout_s=3.0):
    reply = send_cmd(ser, cmd_obj, timeout_s=timeout_s)
    assert reply is not None, f"timeout waiting for reply to {cmd_obj}"
    return reply


def upload(ser, program, timeout_s=3.0):
    reply = cmd(ser, {"cmd": "UPLOAD_PROGRAM", "program": program}, timeout_s=timeout_s)
    return reply


def log_events(ser):
    reply = cmd(ser, {"cmd": "GET_LOG"})
    assert reply["ok"], reply
    return reply["events"]


def wait_idle(ser, timeout_s=5.0):
    deadline = time.time() + timeout_s
    last = None
    while time.time() < deadline:
        reply = cmd(ser, {"cmd": "GET_STATUS"})
        last = reply.get("state")
        if last == "IDLE":
            return
        time.sleep(0.05)
    raise AssertionError(f"never reached IDLE, last state={last}")


# ---------------------------------------------------------------------------

def test_connect_and_info(ser):
    reply = cmd(ser, {"cmd": "CONNECT"})
    assert reply["ok"], reply
    reply = cmd(ser, {"cmd": "GET_INFO"})
    assert reply["ok"], reply
    assert reply["protocol_version"] == 1, reply


def test_linear_timing_and_node_exec(ser):
    program = {
        "version": 1, "name": "t_linear",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VALVE", "params": {"channel": "OUT 1", "state": "on"}},
            {"id": 3, "type": "DELAY", "params": {"duration": 300, "unit": "ms"}},
            {"id": 4, "type": "VALVE", "params": {"channel": "OUT 1", "state": "off"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.6)
    status = cmd(ser, {"cmd": "GET_STATUS"})
    assert status["state"] == "IDLE", status

    events = log_events(ser)
    node_execs = [e for e in events if e["kind"] == "node_exec"]
    assert [e["node_index"] for e in node_execs] == [0, 1, 2, 3], node_execs

    outs = [e for e in events if e["kind"] == "output"]
    assert len(outs) == 2 and outs[0]["value"] == 1 and outs[1]["value"] == 0, outs

    delay_start = next(e["tick"] for e in node_execs if e["node_index"] == 2)
    delay_end = next(e["tick"] for e in node_execs if e["node_index"] == 3)
    elapsed_us = delay_end - delay_start
    assert 295000 <= elapsed_us <= 320000, f"300ms delay measured as {elapsed_us}us"


def test_parallel_branches(ser):
    program = {
        "version": 1, "name": "t_parallel",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VALVE", "params": {"channel": "OUT 1", "state": "on"}},
            {"id": 3, "type": "VALVE", "params": {"channel": "OUT 2", "state": "on"}},
            {"id": 4, "type": "DELAY", "params": {"duration": 50, "unit": "ms"}},
            {"id": 5, "type": "DELAY", "params": {"duration": 80, "unit": "ms"}},
            {"id": 6, "type": "VALVE", "params": {"channel": "OUT 1", "state": "off"}},
            {"id": 7, "type": "VALVE", "params": {"channel": "OUT 2", "state": "off"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 1, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 4, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 5, "port": "in"}},
            {"from": {"node": 4, "port": "out"}, "to": {"node": 6, "port": "in"}},
            {"from": {"node": 5, "port": "out"}, "to": {"node": 7, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.3)
    wait_idle(ser)
    events = log_events(ser)
    outs = {(e["channel"], e["value"]) for e in events if e["kind"] == "output"}
    assert ("OUT 1", 1) in outs and ("OUT 1", 0) in outs, outs
    assert ("OUT 2", 1) in outs and ("OUT 2", 0) in outs, outs
    node_execs = {e["node_index"] for e in events if e["kind"] == "node_exec"}
    assert node_execs == {0, 1, 2, 3, 4, 5, 6}, node_execs


def test_loop_counter(ser):
    program = {
        "version": 1, "name": "t_loop",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            # Was "COUNTER" until 2026-09-18 -- a pure duplicate of LOOP,
            # removed from the catalog. Same back-edge/counting-gate path.
            {"id": 2, "type": "LOOP", "params": {"count": 3}},
            {"id": 3, "type": "VALVE", "params": {"channel": "OUT 1", "state": "on"}},
            {"id": 4, "type": "VALVE", "params": {"channel": "OUT 1", "state": "off"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "continue"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
            {"from": {"node": 4, "port": "out"}, "to": {"node": 2, "port": "in"}},
        ],
    }
    reply = upload(ser, program)
    assert reply["ok"], reply
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.3)
    wait_idle(ser)
    events = log_events(ser)
    on_pulses = [e for e in events if e["kind"] == "output" and e["value"] == 1]
    assert len(on_pulses) == 3, f"expected 3 loop iterations, got {len(on_pulses)}: {events}"


def test_pause_resume_preserves_remaining_time(ser):
    program = {
        "version": 1, "name": "t_pause",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VALVE", "params": {"channel": "OUT 1", "state": "on"}},
            {"id": 3, "type": "DELAY", "params": {"duration": 500, "unit": "ms"}},
            {"id": 4, "type": "VALVE", "params": {"channel": "OUT 1", "state": "off"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    t0 = time.time()
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.1)
    assert cmd(ser, {"cmd": "PAUSE"})["ok"]
    status = cmd(ser, {"cmd": "GET_STATUS"})
    assert status["state"] == "PAUSED", status
    time.sleep(0.3)  # paused -- must not count toward the 500ms delay
    assert cmd(ser, {"cmd": "RESUME"})["ok"]
    wait_idle(ser, timeout_s=3.0)
    total_wall = time.time() - t0
    # ~0.1 (before pause) + 0.3 (paused, doesn't count) + ~0.4 (remaining) = ~0.8s
    assert 0.6 <= total_wall <= 1.1, f"total wall time {total_wall:.3f}s outside expected pause/resume window"


def test_stop_forces_safe_state(ser):
    program = {
        "version": 1, "name": "t_stop",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VALVE", "params": {"channel": "OUT 1", "state": "on", "safeState": "off"}},
            {"id": 3, "type": "DELAY", "params": {"duration": 5, "unit": "s"}},
            {"id": 4, "type": "VALVE", "params": {"channel": "OUT 1", "state": "off"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.1)
    status = cmd(ser, {"cmd": "GET_STATUS"})
    assert status["state"] == "RUNNING", status
    assert cmd(ser, {"cmd": "STOP"})["ok"]
    status = cmd(ser, {"cmd": "GET_STATUS"})
    assert status["state"] == "IDLE", status
    log_events(ser)  # drain whatever accumulated before STOP
    # No node_exec/output should show up after this -- the 5s DELAY context
    # was killed by STOP, not just paused (it would otherwise fire node_exec
    # for the "off" VALVE ~5s from now).
    time.sleep(0.3)
    events = log_events(ser)
    assert events == [], f"expected no further events after STOP, got {events}"


def test_download_program_roundtrip(ser):
    program = {
        "version": 1, "name": "t_roundtrip",
        "nodes": [{"id": 1, "type": "START", "params": {}}, {"id": 2, "type": "END", "params": {}}],
        "connections": [{"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}}],
    }
    assert upload(ser, program)["ok"]
    reply = cmd(ser, {"cmd": "DOWNLOAD_PROGRAM"})
    assert reply["ok"], reply
    assert reply["program"] == program, (reply["program"], program)


def test_rejects_unknown_block_type(ser):
    # VARIABLE became a real block type 2026-09-17 -- use a name that
    # will never be one instead (same fix as test_program_compiler.c's
    # unknown_type test).
    program = {
        "version": 1, "name": "t_bad",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "BOGUS_BLOCK_TYPE", "params": {}},
        ],
        "connections": [{"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}}],
    }
    reply = upload(ser, program)
    assert reply["ok"] is False, reply
    assert reply.get("error") == "block type not compiled by this firmware build", reply
    assert reply.get("node_index") == 1, reply


def test_get_inputs_and_manual_set_output(ser):
    program = {
        "version": 1, "name": "t_io",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "INPUT", "params": {"channel": "PHOTOGATE 1"}},
            {"id": 3, "type": "END", "params": {}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    reply = cmd(ser, {"cmd": "GET_INPUTS"})
    assert reply["ok"], reply
    assert "PHOTOGATE 1" in reply["inputs"], reply
    assert isinstance(reply["inputs"]["PHOTOGATE 1"], bool), reply

    program2 = {
        "version": 1, "name": "t_manual",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VALVE", "params": {"channel": "OUT 1", "state": "on"}},
            {"id": 3, "type": "DELAY", "params": {"duration": 500, "unit": "ms"}},
            {"id": 4, "type": "END", "params": {}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
        ],
    }
    assert upload(ser, program2)["ok"]
    reply = cmd(ser, {"cmd": "SET_OUTPUT", "channel": "OUT 1", "state": "on"})
    assert reply["ok"], reply  # IDLE -- manual mode allowed

    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.05)
    reply = cmd(ser, {"cmd": "SET_OUTPUT", "channel": "OUT 1", "state": "off"})
    assert reply["ok"] is False, reply  # sequence active -- must be refused
    assert cmd(ser, {"cmd": "STOP"})["ok"]


def test_variable_and_value_wiring(ser):
    # VARIABLE (constant) -> LOGIC (2 wired operands) -> VALVE, plus a
    # cascading VARIABLE(constant=1) -> NOT -> IF chain -- the same
    # scenarios firmware/tests/test_conditionals.c covers against the
    # mock HAL, run here against the real compiled firmware end to end.
    # Unified wire model (2026-09-18): each operand is just whatever's
    # wired into the consumer's ordinary "in" port -- no separate value
    # connection to write here anymore.
    and_program = {
        "version": 1, "name": "t_variable_and",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VARIABLE", "params": {"mode": "constant", "value": 1}},
            {"id": 3, "type": "VARIABLE", "params": {"mode": "constant", "value": 0}},
            # Formula syntax since the LOGIC rework (2026-09-21): free
            # boolean expression over NAMED value ports ("a.b" = AND,
            # "a+b" = OR); the old "and"/"or" keywords on the anonymous
            # "in" port are rejected as "malformed LOGIC formula" -- found
            # stale here on 2026-11-01, first hardware run since.
            {"id": 4, "type": "LOGIC", "params": {"formula": "a.b"}},
            {"id": 5, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "on"}},
            {"id": 6, "type": "VALVE", "params": {"channel": "Vanne 2", "state": "on"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 1, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 4, "port": "a"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "b"}},
            {"from": {"node": 4, "port": "true"}, "to": {"node": 5, "port": "in"}},
            {"from": {"node": 4, "port": "false"}, "to": {"node": 6, "port": "in"}},
        ],
    }
    assert upload(ser, and_program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.2)
    events = log_events(ser)
    outs = {(e["channel"], e["value"]) for e in events if e["kind"] == "output"}
    assert ("Vanne 1", 1) not in outs, outs  # 1 AND 0 -> false branch
    assert ("Vanne 2", 1) in outs, outs

    cascade_program = {
        "version": 1, "name": "t_variable_cascade",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VARIABLE", "params": {"mode": "constant", "value": 1}},
            {"id": 3, "type": "NOT", "params": {}},
            # IF removed 2026-09-21 (pure duplicate of LOGIC with a
            # single-variable formula "a" -- see docs/11-reference-blocs.md
            # §11.2). LOGIC's value input is a NAMED port here (not the
            # old anonymous "in"), so the wire below targets port "a".
            {"id": 4, "type": "LOGIC", "params": {"formula": "a"}},
            {"id": 5, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "on"}},
            {"id": 6, "type": "VALVE", "params": {"channel": "Vanne 2", "state": "on"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "false"}, "to": {"node": 4, "port": "a"}},
            {"from": {"node": 4, "port": "true"}, "to": {"node": 5, "port": "in"}},
            {"from": {"node": 4, "port": "false"}, "to": {"node": 6, "port": "in"}},
        ],
    }
    assert upload(ser, cascade_program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.2)
    events = log_events(ser)
    outs = {(e["channel"], e["value"]) for e in events if e["kind"] == "output"}
    assert ("Vanne 1", 1) not in outs, outs  # VARIABLE=1 -> NOT=0 -> IF false branch
    assert ("Vanne 2", 1) in outs, outs

    # Output blocks as value sources (2026-09-18): "Vanne 1 OU Vanne 2 ->
    # déclenche Vanne 3" -- the real use case that prompted extending
    # produces_value to VALVE/DIGITAL_OUTPUT/LASER/SOLENOID/PWM, not just
    # VARIABLE and the logic gates.
    valve_or_program = {
        "version": 1, "name": "t_valve_or_valve",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "on"}},
            {"id": 3, "type": "VALVE", "params": {"channel": "Vanne 2", "state": "off"}},
            {"id": 4, "type": "LOGIC", "params": {"formula": "a+b"}},
            {"id": 5, "type": "VALVE", "params": {"channel": "Vanne 3", "state": "on"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 1, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 4, "port": "a"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "b"}},
            {"from": {"node": 4, "port": "true"}, "to": {"node": 5, "port": "in"}},
        ],
    }
    assert upload(ser, valve_or_program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.2)
    events = log_events(ser)
    outs = {(e["channel"], e["value"]) for e in events if e["kind"] == "output"}
    assert ("Vanne 1", 1) in outs, outs  # commanded ON
    assert ("Vanne 2", 0) in outs, outs  # commanded OFF
    assert ("Vanne 3", 1) in outs, outs  # Vanne1(1) OU Vanne2(0) -> true

    # Unwired value input must be rejected outright, not silently
    # default to 0 -- LOGIC has zero incoming edges at all (not even from
    # START), the only way to get value_source_count == 0 under the
    # unified wire model (any wired-but-bad source hits
    # TF_COMPILE_UNKNOWN_VALUE_SOURCE instead, at the source's index).
    # Was an IF node until IF's removal 2026-09-21 (see cascade_program
    # above) -- same "at least one wired value input" check applies to
    # LOGIC's dynamic arity.
    bad_program = {
        "version": 1, "name": "t_variable_unwired",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "LOGIC", "params": {"formula": "a"}},
            {"id": 3, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "on"}},
        ],
        "connections": [
            {"from": {"node": 2, "port": "true"}, "to": {"node": 3, "port": "in"}},
        ],
    }
    reply = upload(ser, bad_program)
    assert reply["ok"] is False, reply
    assert reply.get("node_index") == 1, reply


def test_merge_join(ser):
    # MERGE / "Convergence" (2026-09-18): a join_race node runs on the
    # FIRST arriving branch and silently absorbs the later one, instead
    # of waiting for both like every other join -- see
    # firmware/tests/test_merge_join.c for the same scenario against the
    # mock HAL. Real timings here (50ms/300ms) are coarse enough to leave
    # plenty of margin over anything measured on this hardware so far.
    program = {
        "version": 1, "name": "t_merge_join",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "DELAY", "params": {"duration": 50, "unit": "ms"}},
            {"id": 3, "type": "DELAY", "params": {"duration": 300, "unit": "ms"}},
            {"id": 4, "type": "MERGE", "params": {}},
            {"id": 5, "type": "VALVE", "params": {"channel": "OUT 1", "state": "on"}},
            {"id": 6, "type": "END", "params": {}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 1, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 4, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
            {"from": {"node": 4, "port": "out"}, "to": {"node": 5, "port": "in"}},
            {"from": {"node": 5, "port": "out"}, "to": {"node": 6, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    # Wait past BOTH branches (50ms winner, 300ms loser) so the loser's
    # late arrival at MERGE has already happened by the time we check --
    # if it were double-executing or double-freeing, this is where it
    # would show up (a crash, a second output write, a second node_exec).
    time.sleep(0.5)
    status = cmd(ser, {"cmd": "GET_STATUS"})
    assert status["state"] == "IDLE", status  # reached END cleanly, no zombie context

    events = log_events(ser)
    node_execs = [e for e in events if e["kind"] == "node_exec"]
    merge_execs = [e for e in node_execs if e["node_index"] == 3]
    assert len(merge_execs) == 1, merge_execs  # winner only, loser silently absorbed

    outs = [e for e in events if e["kind"] == "output"]
    assert len(outs) == 1 and outs[0]["value"] == 1, outs  # OUT 1 turned on exactly once


def test_valve_pulse(ser):
    # VALVE "Impulsion" mode (2026-09-18): state=="pulse" reuses the
    # same hal_pulse_output() mechanism as PULSE_OUTPUT etc. -- see
    # firmware/tests/test_valve_pulse.c for the same scenario against
    # the mock HAL. Must produce a "pulse" log kind, never "output".
    program = {
        "version": 1, "name": "t_valve_pulse",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "pulse", "duration": 5, "unit": "ms"}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.1)
    events = log_events(ser)
    pulses = [e for e in events if e["kind"] == "pulse"]
    outs = [e for e in events if e["kind"] == "output"]
    assert len(pulses) == 1, events  # fired via hal_pulse_output, not hal_digital_write
    assert len(outs) == 0, events    # never went through the plain level-write path


def test_chained_pulses_after_delay_no_hang(ser):
    # Regression guard for the hard board hang of 2026-09-18. This exact
    # shape -- fan-out, a 2s delay, then two pulses chained on the SAME
    # channel -- wedged the board completely: no command ever answered
    # again, physical RESET required. Cause: the GPTimer ISR ran the
    # scheduler directly, so exec() called rmt_transmit() from interrupt
    # context, and the second transmit on a still-busy RMT channel took a
    # path that isn't ISR-safe. Fixed by moving the engine onto its own
    # Core 1 task (example_app/main/main.c) with the ISRs only posting to
    # a queue.
    #
    # Nothing here is subtle: if the fix regresses, the board stops
    # answering and every assertion below fails at the transport level.
    # The bisection that found it showed the pulse COUNT is what matters
    # (1 pulse after the delay was fine, 2 was not), so keep at least two.
    program = {
        "version": 1, "name": "t_chained_pulses",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "DELAY", "params": {"duration": 2, "unit": "s"}},
            {"id": 3, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "pulse", "duration": 20, "unit": "ms"}},
            {"id": 4, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "pulse", "duration": 20, "unit": "ms"}},
            {"id": 5, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "pulse", "duration": 20, "unit": "ms"}},
            {"id": 6, "type": "END", "params": {}},
            # The fan-out branch the original failing graph had -- it is
            # what put a second context in play alongside the delayed one.
            {"id": 7, "type": "DELAY", "params": {"duration": 100, "unit": "ms"}},
            {"id": 8, "type": "END", "params": {}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 1, "port": "out"}, "to": {"node": 7, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
            {"from": {"node": 4, "port": "out"}, "to": {"node": 5, "port": "in"}},
            {"from": {"node": 5, "port": "out"}, "to": {"node": 6, "port": "in"}},
            {"from": {"node": 7, "port": "out"}, "to": {"node": 8, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(2.6)
    # The board answering at all is the real assertion here.
    status = cmd(ser, {"cmd": "GET_STATUS"})
    assert status["state"] == "IDLE", status

    events = log_events(ser)
    pulses = [e for e in events if e["kind"] == "pulse"]
    assert len(pulses) == 3, events


def test_long_pulse(ser):
    # A pulse wider than one RMT symbol can hold (2026-09-18). Until this
    # was fixed, hal_pulse_output() clamped to 32767us, so a 1s VALVE
    # impulsion actually lasted 32.7ms while the journal cheerfully
    # reported 1000000 -- the width is now spread over a train of
    # symbols. What this test can check over USB is that the long pulse
    # is accepted, logged at its real width, and doesn't wedge anything;
    # the ACTUAL electrical width still needs a scope (Phase 7,
    # docs/09-strategie-test-timing.md) and is not asserted here.
    program = {
        "version": 1, "name": "t_long_pulse",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "pulse", "duration": 1, "unit": "s"}},
            {"id": 3, "type": "END", "params": {}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    time.sleep(0.2)
    events = log_events(ser)
    pulses = [e for e in events if e["kind"] == "pulse"]
    assert len(pulses) == 1, events
    assert pulses[0]["value"] == 1000000, pulses  # full width reached the HAL, not a clamped one

    # STOP must be able to cut a long pulse short: unlike a microsecond
    # flash trigger, this one holds a real load open for a whole second.
    assert cmd(ser, {"cmd": "STOP"})["ok"]
    assert cmd(ser, {"cmd": "GET_STATUS"})["state"] == "IDLE"


def test_pulse_trim(ser):
    # Firmware 0.2.2 (2026-11-07): SET_TRIM on a pulse output lengthens or
    # shortens the pulse itself (duration + trim). Trim is sent live during
    # the DELAY, before the pulse executes, as in shooting. Node index is the
    # 0-based position in "nodes": START=0, DELAY=1, VALVE pulse=2, END=3.
    program = {
        "version": 1, "name": "t_pulse_trim",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "DELAY", "params": {"duration": 1, "unit": "s"}},
            {"id": 3, "type": "VALVE", "params": {"channel": "Vanne 1", "state": "pulse", "duration": 200, "unit": "ms"}},
            {"id": 4, "type": "END", "params": {}},
        ],
        "connections": [
            {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
            {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
            {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
        ],
    }
    assert upload(ser, program)["ok"]
    assert cmd(ser, {"cmd": "START"})["ok"]
    reply = cmd(ser, {"cmd": "SET_TRIM", "node": 2, "trim_us": 300000})
    assert reply["ok"], reply
    time.sleep(1.5)
    events = log_events(ser)
    pulses = [e for e in events if e["kind"] == "pulse"]
    assert len(pulses) == 1, events
    assert pulses[0]["value"] == 500000, pulses  # 200 ms + 300 ms trim


class SkipTest(Exception):
    """Test impossible dans cette configuration de banc : signalé, pas en échec."""


def _open_generator():
    """Ouvre le générateur de test et vérifie qu'il répond à STATUS (l'ouverture
    du port le redémarre parfois, parfois non : la bannière « TG ready » n'est
    pas un signal fiable). Lève SkipTest s'il est absent."""
    try:
        gen = serial.Serial(GEN_PORT, 115200, timeout=0.2)
    except (serial.SerialException, OSError) as e:
        raise SkipTest(f"générateur absent sur {GEN_PORT} ({type(e).__name__})")
    time.sleep(1.5)  # laisse finir un éventuel redémarrage
    gen.reset_input_buffer()
    gen.write(b"STATUS\r\n")
    deadline = time.time() + 2.0
    seen = b""
    while time.time() < deadline and b"OK mode=" not in seen:
        seen += gen.read(gen.in_waiting or 1)
    if b"OK mode=" not in seen:
        gen.close()
        raise SkipTest(f"{GEN_PORT} ne répond pas comme le générateur de test")
    return gen


def _gen(gen, line):
    gen.write((line + "\r\n").encode())
    time.sleep(0.3)
    reply = gen.read(gen.in_waiting or 1).decode(errors="replace").strip()
    assert reply.startswith("OK"), f"générateur : {line!r} -> {reply!r}"


def test_lost_edges(ser):
    """GET_STATUS "lost" (firmware 0.3.12) avec de vrais fronts du générateur :
    fronts sans attente correspondante, puis fronts reçus pendant une PAUSE.
    Ne couvre ni « stale » (la file est vidée en quelques µs) ni « queue »."""
    gen = _open_generator()
    try:
        def lost():
            reply = cmd(ser, {"cmd": "GET_STATUS"})
            assert reply["ok"] and "lost" in reply, reply
            return reply["lost"]

        program = {
            "version": 1, "name": "t_lost_edges",
            "nodes": [
                {"id": 1, "type": "START", "params": {}},
                {"id": 2, "type": "INPUT", "params": {"channel": "Entrée 1", "edge": "rising"}},
                {"id": 3, "type": "VALVE", "params": {"channel": "OUT 1", "state": "on"}},
                {"id": 4, "type": "END", "params": {}},
            ],
            "connections": [
                {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
                {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
                {"from": {"node": 3, "port": "out"}, "to": {"node": 4, "port": "in"}},
            ],
        }
        # A : une seule attente, 5 fronts -> 1 consommé, 4 sans attente.
        assert upload(ser, program)["ok"]
        assert lost() == {"paused": 0, "no_waiter": 0, "stale": 0, "queue": 0}
        assert cmd(ser, {"cmd": "START"})["ok"]
        time.sleep(0.2)
        _gen(gen, f"TRAIN 100 10000 5 {GEN_PIN}")
        time.sleep(0.5)
        counts = lost()
        assert counts["no_waiter"] == 4 and counts["paused"] == 0, counts
        assert cmd(ser, {"cmd": "GET_STATUS"})["state"] == "IDLE"

        # B : en PAUSE, 3 fronts perdus ; un front après RESUME termine le programme.
        assert upload(ser, program)["ok"]  # remet les compteurs à zéro
        assert cmd(ser, {"cmd": "START"})["ok"]
        time.sleep(0.2)
        assert cmd(ser, {"cmd": "PAUSE"})["ok"]
        _gen(gen, f"TRAIN 100 10000 3 {GEN_PIN}")
        time.sleep(0.5)
        counts = lost()
        assert counts["paused"] == 3 and counts["no_waiter"] == 0, counts
        assert cmd(ser, {"cmd": "RESUME"})["ok"]
        _gen(gen, f"PULSE 100 {GEN_PIN}")
        time.sleep(0.5)
        counts = lost()
        assert counts["paused"] == 3 and counts["no_waiter"] == 0, counts
        assert cmd(ser, {"cmd": "GET_STATUS"})["state"] == "IDLE"
    finally:
        try:
            _gen(gen, "STOP")
        except Exception:
            pass
        gen.close()


TESTS = [
    test_connect_and_info,
    test_linear_timing_and_node_exec,
    test_parallel_branches,
    test_loop_counter,
    test_pause_resume_preserves_remaining_time,
    test_stop_forces_safe_state,
    test_download_program_roundtrip,
    test_rejects_unknown_block_type,
    test_get_inputs_and_manual_set_output,
    test_variable_and_value_wiring,
    test_merge_join,
    test_valve_pulse,
    test_chained_pulses_after_delay_no_hang,
    test_long_pulse,
    test_pulse_trim,
    test_lost_edges,
]


def main():
    print(f"Opening {PORT} at 115200...")
    passed, failed, skipped = 0, [], []
    with serial.Serial(PORT, 115200, timeout=0.05) as ser:
        time.sleep(1.0)
        for test in TESTS:
            name = test.__name__
            try:
                test(ser)
                print(f"PASS  {name}")
                passed += 1
            except SkipTest as e:
                print(f"SKIP  {name}: {e}")
                skipped.append(name)
            except AssertionError as e:
                print(f"FAIL  {name}: {e}")
                failed.append(name)
            except Exception as e:
                print(f"ERROR {name}: {type(e).__name__}: {e}")
                failed.append(name)
            finally:
                try:
                    cmd(ser, {"cmd": "STOP"})
                except Exception:
                    pass
    ran = len(TESTS) - len(skipped)
    print(f"\n{passed}/{ran} passed"
          + (f", {len(skipped)} skipped ({', '.join(skipped)})" if skipped else "")
          + (f", FAILED: {', '.join(failed)}" if failed else ""))
    return 0 if not failed else 1


if __name__ == "__main__":
    raise SystemExit(main())
