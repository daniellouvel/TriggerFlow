#ifndef TF_UPDATE_H
#define TF_UPDATE_H

/*
 * Mise à jour du firmware par le port USB (2026-11-06), logique portable.
 *
 * Le protocole reçoit une image en morceaux (UPDATE_BEGIN / UPDATE_CHUNK /
 * UPDATE_END, voir docs/04). Ce module ne sait rien de l'ESP32 : l'écriture
 * réelle dans la partition OTA, sa validation et l'activation du démarrage
 * sont fournies par le HAL via tf_update_io_t. Les tests hôte utilisent un
 * faux stockage (firmware/tests/test_update.c).
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TF_UPDATE_CHUNK_MAX 1024 /* octets bruts par UPDATE_CHUNK */

/* Opérations fournies par le HAL. */
typedef struct {
    /* Prépare la partition cible pour une image de `total_size` octets.
     * Renvoie false si l'image ne tient pas ou si la partition est indisponible. */
    bool (*begin)(void *ctx, uint32_t total_size);
    /* Écrit `len` octets à `offset` dans la partition cible. */
    bool (*write)(void *ctx, uint32_t offset, const uint8_t *data, size_t len);
    /* Termine l'écriture. `ok` est vrai si la somme de contrôle est bonne.
     * Si `ok`, la partition devient le démarrage suivant. */
    bool (*finish)(void *ctx, bool ok); /* renvoie false si l'activation échoue */
    void *ctx;
} tf_update_io_t;

typedef struct {
    bool active;
    uint32_t total;        /* taille annoncée par UPDATE_BEGIN */
    uint32_t next_offset;  /* prochain offset attendu (morceaux dans l'ordre) */
    uint32_t expected_crc; /* CRC-32 annoncé par UPDATE_BEGIN */
    uint32_t running_crc;  /* CRC-32 des octets déjà reçus */
} tf_update_state_t;

/* CRC-32 IEEE (zlib, réfléchi, polynôme 0xEDB88320). Même résultat que
 * Python binascii.crc32 : CRC("123456789") = 0xCBF43926. Pour un calcul
 * incrémental, passer le résultat précédent dans `crc` (0 au départ). */
uint32_t tf_crc32(uint32_t crc, const uint8_t *data, size_t len);

/* Décode du base64 standard (avec remplissage '='). Renvoie le nombre
 * d'octets, ou 0 si l'entrée est invalide ou ne tient pas dans `out_cap`. */
size_t tf_base64_decode(const char *in, size_t in_len, uint8_t *out, size_t out_cap);

/* Démarre une mise à jour. Renvoie false (avec `err`) si une mise à jour
 * est déjà en cours ou si le HAL refuse l'image. */
bool tf_update_begin(tf_update_state_t *st, const tf_update_io_t *io,
                     uint32_t total_size, uint32_t expected_crc,
                     char *err, size_t err_cap);

/* Reçoit un morceau. `offset` doit être exactement le prochain offset attendu. */
bool tf_update_chunk(tf_update_state_t *st, const tf_update_io_t *io,
                     uint32_t offset, const char *b64, size_t b64_len,
                     char *err, size_t err_cap);

/* Termine : vérifie que tout est reçu et que le CRC-32 correspond. */
bool tf_update_end(tf_update_state_t *st, const tf_update_io_t *io,
                   char *err, size_t err_cap);

#endif /* TF_UPDATE_H */
