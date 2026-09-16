#ifndef TF_FRAMING_H
#define TF_FRAMING_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/*
 * Wire framing (docs/04-protocole-communication.md §4.3):
 *
 *   [STX 0x02][LEN u16 LE][TYPE u8][PAYLOAD ... LEN octets][CRC16 u16 LE][ETX 0x03]
 *
 * CRC16 variant pinned here (the design doc only said "CRC16", this is
 * the concrete choice): CRC-16/CCITT-FALSE -- poly 0x1021, init 0xFFFF,
 * MSB-first, no input/output reflection, no final XOR. Coverage is
 * TYPE + PAYLOAD (not STX/LEN/ETX, which are structural framing already
 * validated by their fixed values and by LEN itself).
 */

#define TF_STX 0x02
#define TF_ETX 0x03

typedef enum {
    TF_FRAME_ACK = 0x00,   /* command acknowledgement / error, JSON payload */
    TF_FRAME_JSON = 0x01,  /* control-plane command or program, JSON payload */
    TF_FRAME_EVENT = 0x02  /* debug/monitoring event, binary payload */
} tf_frame_type_t;

uint16_t tf_crc16(const uint8_t *data, size_t len);

/* Minimum/maximum frame size helpers, for buffer sizing by callers. */
#define TF_FRAME_OVERHEAD 7 /* STX + LEN(2) + TYPE + CRC(2) + ETX, payload_len == 0 */

/* Encodes one frame into `dst` (capacity `dst_cap`). Returns the number of
 * bytes written, or 0 if `dst_cap` is too small. */
size_t tf_frame_encode(uint8_t *dst, size_t dst_cap, tf_frame_type_t type,
                        const uint8_t *payload, size_t payload_len);

typedef struct {
    tf_frame_type_t type;
    const uint8_t *payload; /* points into the caller's input buffer */
    size_t payload_len;
} tf_frame_t;

typedef enum {
    TF_DECODE_OK = 0,
    TF_DECODE_INCOMPLETE,  /* need more bytes -- not an error, just not there yet */
    TF_DECODE_BAD_STX,     /* src[0] isn't STX -- caller should scan forward for resync */
    TF_DECODE_BAD_ETX,
    TF_DECODE_BAD_CRC
} tf_decode_result_t;

/* Attempts to decode exactly one frame starting at src[0]. On success,
 * fills `out` and `*consumed` (bytes belonging to this frame, including
 * framing overhead) and returns TF_DECODE_OK. On TF_DECODE_BAD_STX, the
 * caller should advance by 1 and retry (resync by scanning for the next
 * STX) -- this is the "search for next valid STX" recovery from
 * docs/04-protocole-communication.md §4.3. On TF_DECODE_BAD_CRC/BAD_ETX,
 * the frame's length field was self-consistent but its content wasn't --
 * also resync by 1. On TF_DECODE_INCOMPLETE, wait for more bytes and
 * retry with the same buffer once extended. */
tf_decode_result_t tf_frame_decode(const uint8_t *src, size_t src_len, tf_frame_t *out, size_t *consumed);

#endif /* TF_FRAMING_H */
