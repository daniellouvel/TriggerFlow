#include "tf_update.h"

#include <string.h>

uint32_t tf_crc32(uint32_t crc, const uint8_t *data, size_t len) {
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) {
            crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
        }
    }
    return ~crc;
}

static int b64_value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

size_t tf_base64_decode(const char *in, size_t in_len, uint8_t *out, size_t out_cap) {
    if (in_len == 0 || in_len % 4 != 0) return 0;
    size_t o = 0;
    for (size_t i = 0; i < in_len; i += 4) {
        int pad = 0;
        int v[4];
        for (int k = 0; k < 4; k++) {
            char c = in[i + k];
            if (c == '=') {
                /* '=' n'est permis qu'aux deux derniers caractères du dernier quartet. */
                if (i + 4 != in_len || k < 2) return 0;
                pad++;
                v[k] = 0;
            } else {
                if (pad > 0) return 0;
                v[k] = b64_value(c);
                if (v[k] < 0) return 0;
            }
        }
        size_t produced = 3 - (size_t)pad;
        if (o + produced > out_cap) return 0;
        uint32_t quad = ((uint32_t)v[0] << 18) | ((uint32_t)v[1] << 12) | ((uint32_t)v[2] << 6) | (uint32_t)v[3];
        out[o++] = (uint8_t)(quad >> 16);
        if (produced > 1) out[o++] = (uint8_t)(quad >> 8);
        if (produced > 2) out[o++] = (uint8_t)quad;
    }
    return o;
}

static void set_err(char *err, size_t cap, const char *msg) {
    if (err && cap > 0) {
        strncpy(err, msg, cap - 1);
        err[cap - 1] = '\0';
    }
}

bool tf_update_begin(tf_update_state_t *st, const tf_update_io_t *io,
                     uint32_t total_size, uint32_t expected_crc,
                     char *err, size_t err_cap) {
    if (st->active) {
        set_err(err, err_cap, "update already in progress");
        return false;
    }
    if (total_size == 0) {
        set_err(err, err_cap, "empty image");
        return false;
    }
    if (!io->begin(io->ctx, total_size)) {
        set_err(err, err_cap, "target partition refused the image");
        return false;
    }
    st->active = true;
    st->total = total_size;
    st->next_offset = 0;
    st->expected_crc = expected_crc;
    st->running_crc = 0;
    return true;
}

bool tf_update_chunk(tf_update_state_t *st, const tf_update_io_t *io,
                     uint32_t offset, const char *b64, size_t b64_len,
                     char *err, size_t err_cap) {
    if (!st->active) {
        set_err(err, err_cap, "no update in progress");
        return false;
    }
    if (offset != st->next_offset) {
        set_err(err, err_cap, "chunk out of order");
        return false;
    }
    uint8_t buf[TF_UPDATE_CHUNK_MAX];
    size_t n = tf_base64_decode(b64, b64_len, buf, sizeof(buf));
    if (n == 0) {
        set_err(err, err_cap, "bad base64 or chunk too large");
        return false;
    }
    if ((uint64_t)st->next_offset + n > st->total) {
        set_err(err, err_cap, "chunk beyond announced size");
        return false;
    }
    if (!io->write(io->ctx, offset, buf, n)) {
        set_err(err, err_cap, "flash write failed");
        return false;
    }
    st->running_crc = tf_crc32(st->running_crc, buf, n);
    st->next_offset += (uint32_t)n;
    return true;
}

bool tf_update_end(tf_update_state_t *st, const tf_update_io_t *io,
                   char *err, size_t err_cap) {
    if (!st->active) {
        set_err(err, err_cap, "no update in progress");
        return false;
    }
    bool complete = st->next_offset == st->total;
    bool crc_ok = complete && st->running_crc == st->expected_crc;
    st->active = false;
    bool activated = io->finish(io->ctx, crc_ok);
    if (!complete) {
        set_err(err, err_cap, "image incomplete");
        return false;
    }
    if (!crc_ok) {
        set_err(err, err_cap, "CRC-32 mismatch");
        return false;
    }
    if (!activated) {
        set_err(err, err_cap, "could not activate the new image");
        return false;
    }
    return true;
}
