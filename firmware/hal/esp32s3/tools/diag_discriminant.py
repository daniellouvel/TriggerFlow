"""
Diagnostic ponctuel (2026-09-21) : test1_discriminant.tfprog signale ne
jamais se terminer tout seul sur la vraie carte alors que la simulation
hote (mock HAL, meme code moteur) le termine correctement a t=10s. Ce
script parle le protocole directement (comme hardware_smoke_test.py) pour
voir precisement ce que fait la carte reelle : upload, START, puis un
GET_STATUS + GET_LOG toutes les secondes pendant 15s.

Usage : fermer la connexion Web Serial de l'editeur, puis
  python diag_discriminant.py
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


PROGRAM = {
  "version": 1,
  "name": "test1_discriminant",
  "nodes": [
    {"id": 17, "type": "END", "params": {}},
    {"id": 19, "type": "CAMERA_TRIGGER", "params": {"channel": "Camera 1", "state": "on", "safeState": "off", "duration": 5, "unit": "ms"}},
    {"id": 20, "type": "DELAY", "params": {"duration": 2, "unit": "s"}},
    {"id": 21, "type": "FLASH_TRIGGER", "params": {"channel": "Flash 1", "state": "pulse", "safeState": "off", "duration": 100, "unit": "us"}},
    {"id": 22, "type": "CAMERA_TRIGGER", "params": {"channel": "Camera 1", "state": "off", "safeState": "off", "duration": 5, "unit": "ms"}},
    {"id": 24, "type": "MERGE", "params": {}},
    {"id": 27, "type": "START", "params": {}},
    {"id": 28, "type": "LOGIC", "params": {"formula": "a+b"}},
    {"id": 29, "type": "DELAY", "params": {"duration": 10, "unit": "s"}},
    {"id": 30, "type": "DELAY", "params": {"duration": 1, "unit": "s"}}
  ],
  "connections": [
    {"from": {"node": 19, "port": "out"}, "to": {"node": 20, "port": "in"}},
    {"from": {"node": 20, "port": "out"}, "to": {"node": 21, "port": "in"}},
    {"from": {"node": 21, "port": "out"}, "to": {"node": 22, "port": "in"}},
    {"from": {"node": 22, "port": "out"}, "to": {"node": 17, "port": "in"}},
    {"from": {"node": 24, "port": "out"}, "to": {"node": 19, "port": "in"}},
    {"from": {"node": 28, "port": "true"}, "to": {"node": 24, "port": "in"}},
    {"from": {"node": 27, "port": "out"}, "to": {"node": 29, "port": "in"}},
    {"from": {"node": 29, "port": "out"}, "to": {"node": 28, "port": "a"}},
    {"from": {"node": 27, "port": "out"}, "to": {"node": 30, "port": "in"}},
    {"from": {"node": 30, "port": "out"}, "to": {"node": 28, "port": "b"}}
  ]
}


def main():
    ser = serial.Serial(PORT, 115200, timeout=0.2)
    time.sleep(0.3)

    r = cmd(ser, {"cmd": "CONNECT"})
    print(f"CONNECT: {r}")

    r = cmd(ser, {"cmd": "UPLOAD_PROGRAM", "program": PROGRAM}, timeout_s=5.0)
    print(f"UPLOAD_PROGRAM: {r}")
    assert r.get("ok"), r

    r = cmd(ser, {"cmd": "START"})
    print(f"START: {r}")
    assert r.get("ok"), r

    t0 = time.time()
    seen_kinds = []
    while time.time() - t0 < 15.0:
        time.sleep(1.0)
        elapsed = time.time() - t0
        status = cmd(ser, {"cmd": "GET_STATUS"})
        log = cmd(ser, {"cmd": "GET_LOG"})
        events = log.get("events", [])
        for e in events:
            seen_kinds.append((round(elapsed, 1), e))
        print(f"t={elapsed:5.1f}s  state={status.get('state')}  new_events={len(events)}")
        for e in events:
            print(f"           {e}")

    print("\n--- resume ---")
    for t, e in seen_kinds:
        print(f"t={t:5.1f}s  {e}")

    ser.close()


if __name__ == "__main__":
    main()
