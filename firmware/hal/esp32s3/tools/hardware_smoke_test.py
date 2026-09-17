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
SET_OUTPUT en mode manuel. Ne teste PAS : lecture d'entrée réelle
(PHOTOGATE/WAIT) faute de capteur branché, précision d'oscilloscope (Phase 7).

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
    payload = json.dumps(cmd_obj).encode("utf-8")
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
            {"id": 2, "type": "COUNTER", "params": {"count": 3}},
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
    program = {
        "version": 1, "name": "t_bad",
        "nodes": [
            {"id": 1, "type": "START", "params": {}},
            {"id": 2, "type": "VARIABLE", "params": {}},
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
            {"id": 2, "type": "PHOTOGATE", "params": {"channel": "PHOTOGATE 1"}},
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
]


def main():
    print(f"Opening {PORT} at 115200...")
    passed, failed = 0, []
    with serial.Serial(PORT, 115200, timeout=0.05) as ser:
        time.sleep(1.0)
        for test in TESTS:
            name = test.__name__
            try:
                test(ser)
                print(f"PASS  {name}")
                passed += 1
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
    print(f"\n{passed}/{len(TESTS)} passed" + (f", FAILED: {', '.join(failed)}" if failed else ""))
    return 0 if not failed else 1


if __name__ == "__main__":
    raise SystemExit(main())
