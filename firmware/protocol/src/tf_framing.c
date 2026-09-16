#include "tf_framing.h"
#include <string.h>

uint16_t tf_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; b++) {
            if (crc & 0x8000) {
                crc = (uint16_t)((crc << 1) ^ 0x1021);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

size_t tf_frame_encode(uint8_t *dst, size_t dst_cap, tf_frame_type_t type,
                        const uint8_t *payload, size_t payload_len) {
    size_t total = TF_FRAME_OVERHEAD + payload_len;
    if (dst_cap < total) return 0;

    size_t i = 0;
    dst[i++] = TF_STX;
    dst[i++] = (uint8_t)(payload_len & 0xFF);
    dst[i++] = (uint8_t)((payload_len >> 8) & 0xFF);
    dst[i++] = (uint8_t)type;
    if (payload_len > 0) {
        memcpy(&dst[i], payload, payload_len);
        i += payload_len;
    }
    uint16_t crc = tf_crc16(&dst[3], 1 + payload_len); /* TYPE + PAYLOAD */
    dst[i++] = (uint8_t)(crc & 0xFF);
    dst[i++] = (uint8_t)((crc >> 8) & 0xFF);
    dst[i++] = TF_ETX;
    return i;
}

tf_decode_result_t tf_frame_decode(const uint8_t *src, size_t src_len, tf_frame_t *out, size_t *consumed) {
    if (src_len < 1) return TF_DECODE_INCOMPLETE;
    if (src[0] != TF_STX) return TF_DECODE_BAD_STX;
    if (src_len < 4) return TF_DECODE_INCOMPLETE;

    uint16_t payload_len = (uint16_t)(src[1] | (src[2] << 8));
    size_t total = TF_FRAME_OVERHEAD + payload_len;
    if (src_len < total) return TF_DECODE_INCOMPLETE;

    if (src[total - 1] != TF_ETX) return TF_DECODE_BAD_ETX;

    uint16_t crc_received = (uint16_t)(src[total - 3] | (src[total - 2] << 8));
    uint16_t crc_computed = tf_crc16(&src[3], 1 + payload_len);
    if (crc_received != crc_computed) return TF_DECODE_BAD_CRC;

    out->type = (tf_frame_type_t)src[3];
    out->payload = &src[4];
    out->payload_len = payload_len;
    *consumed = total;
    return TF_DECODE_OK;
}
