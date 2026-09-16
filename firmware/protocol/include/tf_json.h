#ifndef TF_JSON_H
#define TF_JSON_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/*
 * Minimal, allocation-free JSON tokenizer.
 *
 * Scope: exactly what the program format (docs/05-format-programme.md)
 * and the protocol's JSON commands (docs/04-protocole-communication.md)
 * need -- objects, arrays, strings (with \" \\ \/ \n \t \r escapes),
 * numbers, true/false/null. Not a general-purpose JSON library: no
 * unicode \u escapes, no arbitrary-precision numbers. Tokens are stored
 * in a caller-provided fixed-size array (no malloc anywhere, matching
 * docs/08-synchronisation.md §8.6).
 *
 * Strings are NOT copied or unescaped in place: a token's [start,end)
 * span points directly into the source buffer, which must stay alive as
 * long as the tokens are used. tf_json_streq()/tf_json_string() handle
 * escape decoding on the fly for comparison/extraction.
 */

typedef enum {
    TF_JSON_OBJECT,
    TF_JSON_ARRAY,
    TF_JSON_STRING,
    TF_JSON_PRIMITIVE /* number, true, false, or null -- distinguished by content */
} tf_json_type_t;

typedef struct {
    tf_json_type_t type;
    int start; /* inclusive, into the source buffer */
    int end;   /* exclusive */
    /* Direct children count: for OBJECT, number of key/value PAIRS (so the
     * token array holds 2x this many child tokens); for ARRAY, number of
     * elements; 0 for STRING/PRIMITIVE. */
    int size;
} tf_json_token_t;

/* Parses `js[0..len)` into `tokens` (capacity `max_tokens`). Returns the
 * number of tokens written, or a negative value on error:
 *  -1  malformed input
 *  -2  ran out of token slots
 *  -3  unexpected end of input */
int tf_json_parse(const char *js, size_t len, tf_json_token_t *tokens, size_t max_tokens);

/* True if the STRING token's content equals the given C string. */
bool tf_json_streq(const char *js, const tf_json_token_t *tok, const char *s);

/* Parses a PRIMITIVE token's content as a double. */
double tf_json_number(const char *js, const tf_json_token_t *tok);

/* Copies a STRING token's content into `out` (decoding basic escapes),
 * truncating to `out_cap - 1` and NUL-terminating. Returns the decoded
 * length (before truncation). */
size_t tf_json_string(const char *js, const tf_json_token_t *tok, char *out, size_t out_cap);

/* Index of the value token for `key` inside the OBJECT token at
 * `tokens[obj_idx]`, or -1 if not found. */
int tf_json_object_get(const char *js, const tf_json_token_t *tokens, int obj_idx, const char *key);

/* Index of the `n`th element's token inside the ARRAY token at
 * `tokens[arr_idx]`, or -1 if out of range. */
int tf_json_array_get(const tf_json_token_t *tokens, int arr_idx, int n);

/* Index of the token immediately after the full subtree rooted at `idx`
 * (i.e. skips over all of idx's descendants). Used internally by
 * tf_json_object_get/tf_json_array_get, exposed because program_compiler.c
 * needs it too to walk a "nodes"/"connections" array generically. */
int tf_json_skip(const tf_json_token_t *tokens, int idx);

#endif /* TF_JSON_H */
