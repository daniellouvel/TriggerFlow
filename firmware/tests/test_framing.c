#include "tf_framing.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

void test_framing(TestResult *r) {
    printf("test_framing\n");

    /* Known CRC-16/CCITT-FALSE test vector: CRC16("123456789") == 0x29B1.
     * Pins down that tf_crc16 really is the variant documented in
     * tf_framing.h, not just "some CRC16 or other". */
    TF_CHECK(r, tf_crc16((const uint8_t *)"123456789", 9) == 0x29B1);

    {
        const uint8_t payload[] = { 0x01, 0x02, 0x03, 0xAA, 0xFF };
        uint8_t buf[64];
        size_t n = tf_frame_encode(buf, sizeof(buf), TF_FRAME_JSON, payload, sizeof(payload));
        TF_CHECK(r, n == TF_FRAME_OVERHEAD + sizeof(payload));
        TF_CHECK(r, buf[0] == TF_STX);
        TF_CHECK(r, buf[n - 1] == TF_ETX);

        tf_frame_t out;
        size_t consumed = 0;
        tf_decode_result_t rc = tf_frame_decode(buf, n, &out, &consumed);
        TF_CHECK(r, rc == TF_DECODE_OK);
        TF_CHECK(r, consumed == n);
        TF_CHECK(r, out.type == TF_FRAME_JSON);
        TF_CHECK(r, out.payload_len == sizeof(payload));
        TF_CHECK(r, memcmp(out.payload, payload, sizeof(payload)) == 0);
    }

    {
        /* Empty payload round-trips too (e.g. CONNECT/START/STOP). */
        uint8_t buf[16];
        size_t n = tf_frame_encode(buf, sizeof(buf), TF_FRAME_ACK, NULL, 0);
        TF_CHECK(r, n == TF_FRAME_OVERHEAD);
        tf_frame_t out;
        size_t consumed = 0;
        TF_CHECK(r, tf_frame_decode(buf, n, &out, &consumed) == TF_DECODE_OK);
        TF_CHECK(r, out.payload_len == 0);
    }

    {
        /* Destination buffer too small -> refuse rather than overflow. */
        const uint8_t payload[] = { 1, 2, 3 };
        uint8_t tiny[TF_FRAME_OVERHEAD + 3 - 1];
        TF_CHECK(r, tf_frame_encode(tiny, sizeof(tiny), TF_FRAME_JSON, payload, sizeof(payload)) == 0);
    }

    {
        /* Not enough bytes yet -> INCOMPLETE, not an error (streaming case). */
        uint8_t buf[64];
        const uint8_t payload[] = { 9, 9 };
        size_t n = tf_frame_encode(buf, sizeof(buf), TF_FRAME_JSON, payload, sizeof(payload));
        tf_frame_t out;
        size_t consumed = 0;
        TF_CHECK(r, tf_frame_decode(buf, n - 1, &out, &consumed) == TF_DECODE_INCOMPLETE);
        TF_CHECK(r, tf_frame_decode(buf, 0, &out, &consumed) == TF_DECODE_INCOMPLETE);
    }

    {
        /* Garbage before a valid STX -> BAD_STX, caller resyncs byte by byte. */
        uint8_t buf[64];
        const uint8_t payload[] = { 5 };
        size_t n = tf_frame_encode(buf + 2, sizeof(buf) - 2, TF_FRAME_JSON, payload, sizeof(payload));
        buf[0] = 0x41;
        buf[1] = 0x42;
        tf_frame_t out;
        size_t consumed = 0;
        TF_CHECK(r, tf_frame_decode(buf, n + 2, &out, &consumed) == TF_DECODE_BAD_STX);
        TF_CHECK(r, tf_frame_decode(buf + 1, n + 1, &out, &consumed) == TF_DECODE_BAD_STX);
        TF_CHECK(r, tf_frame_decode(buf + 2, n, &out, &consumed) == TF_DECODE_OK);
    }

    {
        /* Corrupted payload byte -> CRC mismatch is caught, not silently accepted. */
        const uint8_t payload[] = { 1, 2, 3 };
        uint8_t buf[64];
        size_t n = tf_frame_encode(buf, sizeof(buf), TF_FRAME_JSON, payload, sizeof(payload));
        buf[5] ^= 0xFF; /* flip a payload byte */
        tf_frame_t out;
        size_t consumed = 0;
        TF_CHECK(r, tf_frame_decode(buf, n, &out, &consumed) == TF_DECODE_BAD_CRC);
    }

    {
        /* Corrupted ETX -> caught explicitly (distinguishable from CRC failure). */
        const uint8_t payload[] = { 1 };
        uint8_t buf[64];
        size_t n = tf_frame_encode(buf, sizeof(buf), TF_FRAME_JSON, payload, sizeof(payload));
        buf[n - 1] = 0x00;
        tf_frame_t out;
        size_t consumed = 0;
        TF_CHECK(r, tf_frame_decode(buf, n, &out, &consumed) == TF_DECODE_BAD_ETX);
    }
}
