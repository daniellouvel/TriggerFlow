/**
 * Wire framing (docs/04-protocole-communication.md §4.3) -- TypeScript
 * mirror of firmware/protocol/src/tf_framing.c. Same byte layout, same
 * CRC16 variant (CRC-16/CCITT-FALSE, poly 0x1021, init 0xFFFF), so a
 * frame built here decodes correctly with the firmware's C implementation
 * and vice versa.
 *
 *   [STX 0x02][LEN u16 LE][TYPE u8][PAYLOAD ... LEN octets][CRC16 u16 LE][ETX 0x03]
 *
 * No real transport is wired to this yet (Web Serial needs a real
 * ESP32-S3 on the other end, which doesn't exist before Phase 6) -- this
 * module only implements the byte-level contract, so it's ready to plug
 * into a transport later without changing the framing logic.
 */

export const STX = 0x02;
export const ETX = 0x03;
export const FRAME_OVERHEAD = 7; // STX + LEN(2) + TYPE + CRC(2) + ETX, payload_len == 0

export const FrameType = {
  ACK: 0x00,
  JSON: 0x01,
  EVENT: 0x02,
} as const;
export type FrameType = (typeof FrameType)[keyof typeof FrameType];

export function crc16(data: Uint8Array): number {
  let crc = 0xffff;
  for (const byte of data) {
    crc ^= byte << 8;
    for (let b = 0; b < 8; b++) {
      crc = crc & 0x8000 ? ((crc << 1) ^ 0x1021) & 0xffff : (crc << 1) & 0xffff;
    }
  }
  return crc;
}

export function encodeFrame(type: FrameType, payload: Uint8Array): Uint8Array {
  const total = FRAME_OVERHEAD + payload.length;
  const out = new Uint8Array(total);
  out[0] = STX;
  out[1] = payload.length & 0xff;
  out[2] = (payload.length >> 8) & 0xff;
  out[3] = type;
  out.set(payload, 4);
  const crc = crc16(out.subarray(3, 4 + payload.length)); // TYPE + PAYLOAD
  out[4 + payload.length] = crc & 0xff;
  out[5 + payload.length] = (crc >> 8) & 0xff;
  out[6 + payload.length] = ETX;
  return out;
}

export type DecodeResult =
  | { ok: true; type: FrameType; payload: Uint8Array; consumed: number }
  | { ok: false; reason: "incomplete" | "bad_stx" | "bad_etx" | "bad_crc" };

export function decodeFrame(src: Uint8Array): DecodeResult {
  if (src.length < 1) return { ok: false, reason: "incomplete" };
  if (src[0] !== STX) return { ok: false, reason: "bad_stx" };
  if (src.length < 4) return { ok: false, reason: "incomplete" };

  const payloadLen = src[1] | (src[2] << 8);
  const total = FRAME_OVERHEAD + payloadLen;
  if (src.length < total) return { ok: false, reason: "incomplete" };
  if (src[total - 1] !== ETX) return { ok: false, reason: "bad_etx" };

  const crcReceived = src[total - 3] | (src[total - 2] << 8);
  const crcComputed = crc16(src.subarray(3, 4 + payloadLen));
  if (crcReceived !== crcComputed) return { ok: false, reason: "bad_crc" };

  return {
    ok: true,
    type: src[3] as FrameType,
    payload: src.subarray(4, 4 + payloadLen),
    consumed: total,
  };
}
