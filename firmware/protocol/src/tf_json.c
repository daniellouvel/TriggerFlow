#include "tf_json.h"
#include <string.h>
#include <stdlib.h>

typedef struct {
    const char *js;
    size_t len;
    size_t pos;
    tf_json_token_t *tokens;
    size_t max_tokens;
    int num_tokens;
} parser_t;

static int alloc_token(parser_t *p, tf_json_type_t type) {
    if ((size_t)p->num_tokens >= p->max_tokens) return -2;
    int idx = p->num_tokens++;
    p->tokens[idx].type = type;
    p->tokens[idx].start = -1;
    p->tokens[idx].end = -1;
    p->tokens[idx].size = 0;
    return idx;
}

static void skip_ws(parser_t *p) {
    while (p->pos < p->len) {
        char c = p->js[p->pos];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') p->pos++;
        else break;
    }
}

static int parse_string(parser_t *p) {
    if (p->js[p->pos] != '"') return -1;
    p->pos++;
    size_t content_start = p->pos;
    while (p->pos < p->len) {
        char c = p->js[p->pos];
        if (c == '"') {
            int idx = alloc_token(p, TF_JSON_STRING);
            if (idx < 0) return idx;
            p->tokens[idx].start = (int)content_start;
            p->tokens[idx].end = (int)p->pos;
            p->pos++;
            return idx;
        }
        if (c == '\\') {
            p->pos++;
            if (p->pos >= p->len) return -3;
        }
        p->pos++;
    }
    return -3;
}

static int parse_primitive(parser_t *p) {
    size_t start = p->pos;
    while (p->pos < p->len) {
        char c = p->js[p->pos];
        if (c == ',' || c == '}' || c == ']' || c == ' ' || c == '\t' || c == '\n' || c == '\r') break;
        p->pos++;
    }
    if (p->pos == start) return -1;
    int idx = alloc_token(p, TF_JSON_PRIMITIVE);
    if (idx < 0) return idx;
    p->tokens[idx].start = (int)start;
    p->tokens[idx].end = (int)p->pos;
    return idx;
}

static int parse_value(parser_t *p);

static int parse_array(parser_t *p) {
    int idx = alloc_token(p, TF_JSON_ARRAY);
    if (idx < 0) return idx;
    int start = (int)p->pos;
    p->pos++;
    skip_ws(p);
    if (p->pos < p->len && p->js[p->pos] == ']') {
        p->pos++;
        p->tokens[idx].start = start;
        p->tokens[idx].end = (int)p->pos;
        return idx;
    }
    int count = 0;
    for (;;) {
        skip_ws(p);
        int child = parse_value(p);
        if (child < 0) return child;
        count++;
        skip_ws(p);
        if (p->pos >= p->len) return -3;
        if (p->js[p->pos] == ',') { p->pos++; continue; }
        if (p->js[p->pos] == ']') { p->pos++; break; }
        return -1;
    }
    p->tokens[idx].start = start;
    p->tokens[idx].end = (int)p->pos;
    p->tokens[idx].size = count;
    return idx;
}

static int parse_object(parser_t *p) {
    int idx = alloc_token(p, TF_JSON_OBJECT);
    if (idx < 0) return idx;
    int start = (int)p->pos;
    p->pos++;
    skip_ws(p);
    if (p->pos < p->len && p->js[p->pos] == '}') {
        p->pos++;
        p->tokens[idx].start = start;
        p->tokens[idx].end = (int)p->pos;
        return idx;
    }
    int count = 0;
    for (;;) {
        skip_ws(p);
        if (p->pos >= p->len || p->js[p->pos] != '"') return -1;
        int key = parse_string(p);
        if (key < 0) return key;
        skip_ws(p);
        if (p->pos >= p->len || p->js[p->pos] != ':') return -1;
        p->pos++;
        skip_ws(p);
        int value = parse_value(p);
        if (value < 0) return value;
        (void)key;
        count++;
        skip_ws(p);
        if (p->pos >= p->len) return -3;
        if (p->js[p->pos] == ',') { p->pos++; continue; }
        if (p->js[p->pos] == '}') { p->pos++; break; }
        return -1;
    }
    p->tokens[idx].start = start;
    p->tokens[idx].end = (int)p->pos;
    p->tokens[idx].size = count;
    return idx;
}

static int parse_value(parser_t *p) {
    skip_ws(p);
    if (p->pos >= p->len) return -3;
    char c = p->js[p->pos];
    if (c == '{') return parse_object(p);
    if (c == '[') return parse_array(p);
    if (c == '"') return parse_string(p);
    return parse_primitive(p);
}

int tf_json_parse(const char *js, size_t len, tf_json_token_t *tokens, size_t max_tokens) {
    parser_t p = { js, len, 0, tokens, max_tokens, 0 };
    int root = parse_value(&p);
    if (root < 0) return root;
    return p.num_tokens;
}

static bool decode_next(const char *js, size_t *i, size_t end, char *out) {
    char c = js[*i];
    if (c == '\\') {
        (*i)++;
        if (*i >= end) return false;
        char e = js[*i];
        switch (e) {
            case '"': *out = '"'; break;
            case '\\': *out = '\\'; break;
            case '/': *out = '/'; break;
            case 'n': *out = '\n'; break;
            case 't': *out = '\t'; break;
            case 'r': *out = '\r'; break;
            default: *out = e; break;
        }
        (*i)++;
        return true;
    }
    *out = c;
    (*i)++;
    return true;
}

bool tf_json_streq(const char *js, const tf_json_token_t *tok, const char *s) {
    if (tok->type != TF_JSON_STRING) return false;
    size_t i = (size_t)tok->start;
    size_t end = (size_t)tok->end;
    size_t si = 0;
    while (i < end) {
        char c;
        if (!decode_next(js, &i, end, &c)) return false;
        if (s[si] == '\0' || s[si] != c) return false;
        si++;
    }
    return s[si] == '\0';
}

size_t tf_json_string(const char *js, const tf_json_token_t *tok, char *out, size_t out_cap) {
    if (out_cap == 0) return 0;
    if (tok->type != TF_JSON_STRING) { out[0] = '\0'; return 0; }
    size_t i = (size_t)tok->start;
    size_t end = (size_t)tok->end;
    size_t oi = 0;
    size_t decoded_len = 0;
    while (i < end) {
        char c;
        if (!decode_next(js, &i, end, &c)) break;
        decoded_len++;
        if (oi + 1 < out_cap) out[oi++] = c;
    }
    out[oi < out_cap ? oi : out_cap - 1] = '\0';
    return decoded_len;
}

double tf_json_number(const char *js, const tf_json_token_t *tok) {
    if (tok->type != TF_JSON_PRIMITIVE) return 0.0;
    char buf[32];
    size_t len = (size_t)(tok->end - tok->start);
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, js + tok->start, len);
    buf[len] = '\0';
    return strtod(buf, NULL);
}

int tf_json_skip(const tf_json_token_t *tokens, int idx) {
    int next = idx + 1;
    int children = tokens[idx].size;
    if (tokens[idx].type == TF_JSON_OBJECT) children *= 2;
    for (int i = 0; i < children; i++) {
        next = tf_json_skip(tokens, next);
    }
    return next;
}

int tf_json_object_get(const char *js, const tf_json_token_t *tokens, int obj_idx, const char *key) {
    if (tokens[obj_idx].type != TF_JSON_OBJECT) return -1;
    int cursor = obj_idx + 1;
    for (int i = 0; i < tokens[obj_idx].size; i++) {
        int key_idx = cursor;
        int value_idx = key_idx + 1;
        if (tf_json_streq(js, &tokens[key_idx], key)) return value_idx;
        cursor = tf_json_skip(tokens, value_idx);
    }
    return -1;
}

int tf_json_array_get(const tf_json_token_t *tokens, int arr_idx, int n) {
    if (tokens[arr_idx].type != TF_JSON_ARRAY) return -1;
    if (n < 0 || n >= tokens[arr_idx].size) return -1;
    int cursor = arr_idx + 1;
    for (int i = 0; i < n; i++) {
        cursor = tf_json_skip(tokens, cursor);
    }
    return cursor;
}
