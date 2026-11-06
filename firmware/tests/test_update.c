#include "tf_update.h"
#include "tf_commands.h"
#include "tf_version.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * Mise à jour firmware (protocol/src/tf_update.c) : CRC-32, base64 et le
 * déroulé begin / chunk / end, avec un faux stockage à la place de la
 * partition OTA.
 */

typedef struct {
    uint8_t store[8192];
    uint32_t begun_size;
    bool begin_ok;
    int finish_calls;
    bool finish_ok;
    int writes;
} mock_flash_t;

static bool m_begin(void *ctx, uint32_t total) {
    mock_flash_t *m = ctx;
    if (!m->begin_ok || total > sizeof(m->store)) return false;
    m->begun_size = total;
    return true;
}
static bool m_write(void *ctx, uint32_t offset, const uint8_t *data, size_t len) {
    mock_flash_t *m = ctx;
    m->writes++;
    memcpy(&m->store[offset], data, len);
    return true;
}
static bool m_finish(void *ctx, bool ok) {
    mock_flash_t *m = ctx;
    m->finish_calls++;
    m->finish_ok = ok;
    return true;
}

static tf_update_io_t make_io(mock_flash_t *m) {
    tf_update_io_t io = { m_begin, m_write, m_finish, m };
    return io;
}

/* Encodeur base64 de test (la carte ne fait que décoder). */
static size_t b64_encode(const uint8_t *in, size_t n, char *out) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t a = in[i];
        uint32_t b = i + 1 < n ? in[i + 1] : 0;
        uint32_t c = i + 2 < n ? in[i + 2] : 0;
        uint32_t q = (a << 16) | (b << 8) | c;
        out[o++] = T[(q >> 18) & 63];
        out[o++] = T[(q >> 12) & 63];
        out[o++] = i + 1 < n ? T[(q >> 6) & 63] : '=';
        out[o++] = i + 2 < n ? T[q & 63] : '=';
    }
    out[o] = '\0';
    return o;
}

void test_update(TestResult *r) {
    printf("test_update\n");
    char err[64];

    /* CRC-32 : vecteur de référence (zlib / binascii.crc32). */
    TF_CHECK(r, tf_crc32(0, (const uint8_t *)"123456789", 9) == 0xCBF43926u);
    /* Calcul incrémental = calcul d'un coup. */
    uint32_t part = tf_crc32(0, (const uint8_t *)"12345", 5);
    TF_CHECK(r, tf_crc32(part, (const uint8_t *)"6789", 4) == 0xCBF43926u);

    /* Base64 : vecteurs standards et rejets. */
    uint8_t out[16];
    TF_CHECK(r, tf_base64_decode("TWFu", 4, out, sizeof(out)) == 3 && memcmp(out, "Man", 3) == 0);
    TF_CHECK(r, tf_base64_decode("TWE=", 4, out, sizeof(out)) == 2 && memcmp(out, "Ma", 2) == 0);
    TF_CHECK(r, tf_base64_decode("TQ==", 4, out, sizeof(out)) == 1 && out[0] == 'M');
    TF_CHECK(r, tf_base64_decode("TW!u", 4, out, sizeof(out)) == 0);   /* caractère invalide */
    TF_CHECK(r, tf_base64_decode("T===", 4, out, sizeof(out)) == 0);   /* remplissage mal placé */
    TF_CHECK(r, tf_base64_decode("TWF", 3, out, sizeof(out)) == 0);    /* longueur non multiple de 4 */
    TF_CHECK(r, tf_base64_decode("TWFu", 4, out, 2) == 0);             /* sortie trop petite */

    /* Déroulé complet : image de 2500 octets en trois morceaux. */
    uint8_t image[2500];
    for (size_t i = 0; i < sizeof(image); i++) image[i] = (uint8_t)(i * 7 + 3);
    uint32_t crc = tf_crc32(0, image, sizeof(image));
    {
        mock_flash_t m = { .begin_ok = true };
        tf_update_io_t io = make_io(&m);
        tf_update_state_t st = {0};
        TF_CHECK(r, tf_update_begin(&st, &io, sizeof(image), crc, err, sizeof(err)));
        uint32_t off = 0;
        while (off < sizeof(image)) {
            size_t n = sizeof(image) - off < TF_UPDATE_CHUNK_MAX ? sizeof(image) - off : TF_UPDATE_CHUNK_MAX;
            char b64[2 * TF_UPDATE_CHUNK_MAX];
            b64_encode(&image[off], n, b64);
            TF_CHECK(r, tf_update_chunk(&st, &io, off, b64, strlen(b64), err, sizeof(err)));
            off += (uint32_t)n;
        }
        TF_CHECK(r, tf_update_end(&st, &io, err, sizeof(err)));
        TF_CHECK(r, m.finish_calls == 1 && m.finish_ok);
        TF_CHECK(r, memcmp(m.store, image, sizeof(image)) == 0);
        TF_CHECK(r, m.writes == 3);
        TF_CHECK(r, !st.active);
    }

    /* Morceau hors d'ordre : refusé, rien écrit, la mise à jour reste active. */
    {
        mock_flash_t m = { .begin_ok = true };
        tf_update_io_t io = make_io(&m);
        tf_update_state_t st = {0};
        TF_CHECK(r, tf_update_begin(&st, &io, sizeof(image), crc, err, sizeof(err)));
        char b64[16];
        b64_encode(image, 3, b64);
        TF_CHECK(r, !tf_update_chunk(&st, &io, 1024, b64, strlen(b64), err, sizeof(err)));
        TF_CHECK(r, m.writes == 0 && st.active);
    }

    /* CRC faux : la fin échoue et le HAL est prévenu (ok = faux). */
    {
        mock_flash_t m = { .begin_ok = true };
        tf_update_io_t io = make_io(&m);
        tf_update_state_t st = {0};
        TF_CHECK(r, tf_update_begin(&st, &io, sizeof(image), crc ^ 1u, err, sizeof(err)));
        for (uint32_t off = 0; off < sizeof(image); off += TF_UPDATE_CHUNK_MAX) {
            size_t n = sizeof(image) - off < TF_UPDATE_CHUNK_MAX ? sizeof(image) - off : TF_UPDATE_CHUNK_MAX;
            char b64[2 * TF_UPDATE_CHUNK_MAX];
            b64_encode(&image[off], n, b64);
            TF_CHECK(r, tf_update_chunk(&st, &io, off, b64, strlen(b64), err, sizeof(err)));
        }
        TF_CHECK(r, !tf_update_end(&st, &io, err, sizeof(err)));
        TF_CHECK(r, m.finish_calls == 1 && !m.finish_ok);
    }

    /* Fin avant la fin de l'image : refusée, HAL prévenu. */
    {
        mock_flash_t m = { .begin_ok = true };
        tf_update_io_t io = make_io(&m);
        tf_update_state_t st = {0};
        TF_CHECK(r, tf_update_begin(&st, &io, sizeof(image), crc, err, sizeof(err)));
        char b64[2 * TF_UPDATE_CHUNK_MAX];
        b64_encode(image, 1024, b64);
        TF_CHECK(r, tf_update_chunk(&st, &io, 0, b64, strlen(b64), err, sizeof(err)));
        TF_CHECK(r, !tf_update_end(&st, &io, err, sizeof(err)));
        TF_CHECK(r, m.finish_calls == 1 && !m.finish_ok);
    }

    /* Deux mises à jour en même temps : refusé. Image refusée par le HAL : refusé. */
    {
        mock_flash_t m = { .begin_ok = true };
        tf_update_io_t io = make_io(&m);
        tf_update_state_t st = {0};
        TF_CHECK(r, tf_update_begin(&st, &io, sizeof(image), crc, err, sizeof(err)));
        TF_CHECK(r, !tf_update_begin(&st, &io, sizeof(image), crc, err, sizeof(err)));
        mock_flash_t refuse = { .begin_ok = false };
        tf_update_io_t io2 = make_io(&refuse);
        tf_update_state_t st2 = {0};
        TF_CHECK(r, !tf_update_begin(&st2, &io2, sizeof(image), crc, err, sizeof(err)));
        TF_CHECK(r, !st2.active);
    }

    /* Image plus grande que la partition : refusée au début. */
    {
        mock_flash_t m = { .begin_ok = true };
        tf_update_io_t io = make_io(&m);
        tf_update_state_t st = {0};
        TF_CHECK(r, !tf_update_begin(&st, &io, sizeof(m.store) + 1, crc, err, sizeof(err)));
    }
}

/* Les commandes UPDATE_* passent par tf_dispatch_command (protocole réel). */
static size_t dispatch(tf_device_t *dev, const char *cmd, char *out, size_t cap) {
    return tf_dispatch_command(dev, cmd, strlen(cmd), out, cap);
}

void test_update_commands(TestResult *r) {
    printf("test_update_commands\n");
    static uint8_t image[1500];
    for (size_t i = 0; i < sizeof(image); i++) image[i] = (uint8_t)(i * 13 + 5);
    uint32_t crc = tf_crc32(0, image, sizeof(image));

    static tf_device_t dev;
    mock_flash_t m = { .begin_ok = true };
    tf_device_init(&dev);
    tf_update_io_t io = make_io(&m);
    tf_device_set_update_io(&dev, &io);

    char out[512];
    char cmd[2048];

    /* Sans stockage branché : refusé. */
    tf_device_t bare;
    tf_device_init(&bare);
    dispatch(&bare, "{\"cmd\":\"UPDATE_BEGIN\",\"size\":1500,\"crc32\":1}", out, sizeof(out));
    TF_CHECK(r, strstr(out, "update not supported") != NULL);

    /* Début, puis deux morceaux, puis fin. */
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"UPDATE_BEGIN\",\"size\":%u,\"crc32\":%u}", (unsigned)sizeof(image), (unsigned)crc);
    dispatch(&dev, cmd, out, sizeof(out));
    TF_CHECK(r, strstr(out, "\"ok\":true") != NULL);

    char b64[2048];
    b64_encode(image, 1024, b64);
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"UPDATE_CHUNK\",\"offset\":0,\"data\":\"%s\"}", b64);
    dispatch(&dev, cmd, out, sizeof(out));
    TF_CHECK(r, strstr(out, "\"ok\":true") != NULL);

    b64_encode(image + 1024, sizeof(image) - 1024, b64);
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"UPDATE_CHUNK\",\"offset\":1024,\"data\":\"%s\"}", b64);
    dispatch(&dev, cmd, out, sizeof(out));
    TF_CHECK(r, strstr(out, "\"ok\":true") != NULL);

    dispatch(&dev, "{\"cmd\":\"UPDATE_END\"}", out, sizeof(out));
    TF_CHECK(r, strstr(out, "\"restart\":true") != NULL);
    TF_CHECK(r, m.finish_calls == 1 && m.finish_ok);
    TF_CHECK(r, memcmp(m.store, image, sizeof(image)) == 0);

    /* Morceau hors ordre : erreur explicite. */
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"UPDATE_BEGIN\",\"size\":%u,\"crc32\":%u}", (unsigned)sizeof(image), (unsigned)crc);
    dispatch(&dev, cmd, out, sizeof(out));
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"UPDATE_CHUNK\",\"offset\":512,\"data\":\"%s\"}", b64);
    dispatch(&dev, cmd, out, sizeof(out));
    TF_CHECK(r, strstr(out, "out of order") != NULL);

    /* GET_INFO annonce la version du firmware (tf_version.h). */
    dispatch(&dev, "{\"cmd\":\"GET_INFO\"}", out, sizeof(out));
    TF_CHECK(r, strstr(out, "\"firmware_version\":\"" TF_FW_VERSION "\"") != NULL);
}
