#include "tg_core.h"

#include <string.h>

/* ---- Broches ---------------------------------------------------------- */

tg_err tg_check_pin(int gpio) {
    if (gpio < 0 || gpio > (int)TG_MAX_GPIO) {
        return TG_E_PIN_RANGE;
    }
    /* GPIO22 à GPIO25 n'existent pas sur l'ESP32-S3. */
    if (gpio >= 22 && gpio <= 25) {
        return TG_E_PIN_RANGE;
    }
    switch (gpio) {
    case 0:   /* strap BOOT */
    case 3:   /* strap JTAG */
    case 19:  /* USB natif D- */
    case 20:  /* USB natif D+ */
    case 43:  /* UART0 TX : console série */
    case 44:  /* UART0 RX : console série */
    case 45:  /* strap VDD_SPI */
    case 46:  /* strap ROM log */
        return TG_E_PIN_FORBIDDEN;
    default:
        break;
    }
    /* GPIO26-32 : flash interne du module. GPIO33-37 : PSRAM octale
     * (N16R8). Aucune ne doit servir de sortie. */
    if (gpio >= 26 && gpio <= 37) {
        return TG_E_PIN_FORBIDDEN;
    }
    return TG_OK;
}

tg_err tg_parse_pin_list(const char *s, int *pins, size_t cap, size_t *n) {
    size_t k = 0;
    *n = 0;
    if (s == NULL) return TG_OK;
    while (*s) {
        if (*s == ',' || *s == ' ' || *s == '\t') { s++; continue; }
        if (*s < '0' || *s > '9') return TG_E_NUMBER;
        int v = 0;
        while (*s >= '0' && *s <= '9') {
            if (v > 99) return TG_E_PIN_RANGE;   /* évite le débordement */
            v = v * 10 + (*s - '0');
            s++;
        }
        if (*s && *s != ',' && *s != ' ' && *s != '\t') return TG_E_NUMBER;
        tg_err e = tg_check_pin(v);
        if (e != TG_OK) return e;
        if (k >= cap) return TG_E_TOO_LONG;
        pins[k++] = v;
    }
    *n = k;
    return TG_OK;
}

/* ---- Texte d'erreur -------------------------------------------------- */

const char *tg_err_reason(tg_err e) {
    switch (e) {
    case TG_OK:             return "ok";
    case TG_E_EMPTY:        return "empty";
    case TG_E_LONG:         return "line_too_long";
    case TG_E_UNKNOWN:      return "unknown_command";
    case TG_E_SYNTAX:       return "syntax";
    case TG_E_NUMBER:       return "bad_number";
    case TG_E_PIN_RANGE:    return "pin_range";
    case TG_E_PIN_FORBIDDEN: return "pin_forbidden";
    case TG_E_FREQ:         return "freq_range";
    case TG_E_WIDTH:        return "width_range";
    case TG_E_PERIOD:       return "period_range";
    case TG_E_PERIOD_WIDTH: return "period_not_above_width";
    case TG_E_COUNT:        return "count_range";
    case TG_E_TOO_LONG:     return "pattern_too_long";
    case TG_E_RMT:          return "rmt_unavailable";
    }
    return "unknown_error";
}

/* ---- Analyse --------------------------------------------------------- */

static int is_sep(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/* Comparaison insensible à la casse, pour les mots-clés seulement. */
static int keyword_is(const char *tok, const char *kw) {
    while (*tok && *kw) {
        char a = *tok, b = *kw;
        if (a >= 'a' && a <= 'z') a = (char)(a - 32);
        if (b >= 'a' && b <= 'z') b = (char)(b - 32);
        if (a != b) return 0;
        tok++;
        kw++;
    }
    return *tok == '\0' && *kw == '\0';
}

/* Entier décimal pur, sans signe ni espace. Saturé à 2^32 pour que la
 * comparaison de bornes reste exacte sans débordement. */
static int parse_digits(const char *s, uint32_t *out) {
    uint64_t v = 0;
    if (!s || !*s) return 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9') return 0;
        v = v * 10u + (uint64_t)(*s - '0');
        if (v > 0xFFFFFFFFu) v = 0x100000000ull;
    }
    *out = (uint32_t)v;
    return 1;
}

tg_err tg_parse_line(const char *line, tg_cmd *out) {
    char buf[TG_LINE_MAX];
    const char *tok[6];
    size_t ntok = 0;
    size_t len;
    char *p;
    uint32_t freq = 0, width = 0, period = 0, count = 0, pin = 0;
    tg_err e;

    memset(out, 0, sizeof *out);
    out->kind = TG_CMD_INVALID;

    if (!line) return TG_E_EMPTY;
    len = strlen(line);
    if (len >= sizeof buf) return TG_E_LONG;
    memcpy(buf, line, len + 1);

    p = buf;
    while (*p) {
        if (is_sep(*p)) {
            *p = '\0';
            p++;
            continue;
        }
        if (ntok >= 6) return TG_E_SYNTAX;
        tok[ntok++] = p;
        while (*p && !is_sep(*p)) p++;
    }
    if (ntok == 0) return TG_E_EMPTY;

    if (keyword_is(tok[0], "STOP") || keyword_is(tok[0], "STATUS")) {
        if (ntok != 1) return TG_E_SYNTAX;
        out->kind = keyword_is(tok[0], "STOP") ? TG_CMD_STOP : TG_CMD_STATUS;
        return TG_OK;
    }

    if (keyword_is(tok[0], "SQUARE")) {
        if (ntok != 3) return TG_E_SYNTAX;
        if (!parse_digits(tok[1], &freq) || !parse_digits(tok[2], &pin)) return TG_E_NUMBER;
        if (freq < 1u || freq > TG_MAX_FREQ_HZ) return TG_E_FREQ;
        if (pin > TG_MAX_GPIO) return TG_E_PIN_RANGE;
        e = tg_check_pin((int)pin);
        if (e != TG_OK) return e;
        out->kind = TG_CMD_SQUARE;
        out->freq_hz = freq;
        out->gpio = (int)pin;
        return TG_OK;
    }

    if (keyword_is(tok[0], "PULSE")) {
        if (ntok != 3) return TG_E_SYNTAX;
        if (!parse_digits(tok[1], &width) || !parse_digits(tok[2], &pin)) return TG_E_NUMBER;
        if (width < 1u || width > TG_MAX_PULSE_US) return TG_E_WIDTH;
        if (pin > TG_MAX_GPIO) return TG_E_PIN_RANGE;
        e = tg_check_pin((int)pin);
        if (e != TG_OK) return e;
        out->kind = TG_CMD_PULSE;
        out->width_us = width;
        out->gpio = (int)pin;
        return TG_OK;
    }

    if (keyword_is(tok[0], "TRAIN")) {
        if (ntok != 5) return TG_E_SYNTAX;
        if (!parse_digits(tok[1], &width) || !parse_digits(tok[2], &period) ||
            !parse_digits(tok[3], &count) || !parse_digits(tok[4], &pin)) {
            return TG_E_NUMBER;
        }
        if (width < 1u || width > TG_MAX_PULSE_US) return TG_E_WIDTH;
        if (period < 1u || period > TG_MAX_PULSE_US) return TG_E_PERIOD;
        if (period <= width) return TG_E_PERIOD_WIDTH;
        if (count < 1u || count > TG_MAX_COUNT) return TG_E_COUNT;
        if (pin > TG_MAX_GPIO) return TG_E_PIN_RANGE;
        e = tg_check_pin((int)pin);
        if (e != TG_OK) return e;
        out->kind = TG_CMD_TRAIN;
        out->width_us = width;
        out->period_us = period;
        out->count = count;
        out->gpio = (int)pin;
        return TG_OK;
    }

    return TG_E_UNKNOWN;
}

/* ---- Motif ----------------------------------------------------------- */

tg_err tg_build_pattern(const tg_cmd *c, uint8_t idle, tg_pattern *out) {
    uint32_t p, w, per;
    uint8_t lvl_idle = idle ? 1u : 0u;
    uint8_t lvl_active = (uint8_t)(1u - lvl_idle);

    memset(out, 0, sizeof *out);
    out->eot_level = lvl_idle;

    switch (c->kind) {
    case TG_CMD_SQUARE:
        /* Période arrondie au tick le plus proche, puis rendue paire pour
         * que le rapport cyclique soit exactement 50 %. */
        p = (TG_TICK_HZ + c->freq_hz / 2u) / c->freq_hz;
        if (p & 1u) p++;
        if (p < 2u * 10u) return TG_E_FREQ;   /* demi-période < 1 µs */
        out->seg[0].ticks = p / 2u;
        out->seg[0].level = lvl_active;
        out->seg[1].ticks = p / 2u;
        out->seg[1].level = lvl_idle;
        out->nseg = 2;
        out->loop_count = -1;
        out->period_ticks = p;
        return TG_OK;

    case TG_CMD_PULSE:
        /* Un seul front actif, puis un tick de repos : la broche finit au
         * niveau de repos sans dépendre de la fin de la transmission. */
        w = c->width_us * TG_TICKS_PER_US;
        out->seg[0].ticks = w;
        out->seg[0].level = lvl_active;
        /* Repos de 1 µs (10 ticks), pas 1 tick : une demi-symbole de 1 tick
         * suivie du marqueur de fin rejouait la trame (PULSE, 2026-12-02). */
        out->seg[1].ticks = TG_TICKS_PER_US;
        out->seg[1].level = lvl_idle;
        out->nseg = 2;
        out->loop_count = 0;
        return TG_OK;

    case TG_CMD_TRAIN:
        w = c->width_us * TG_TICKS_PER_US;
        per = c->period_us * TG_TICKS_PER_US;
        if (per <= w) return TG_E_PERIOD_WIDTH;
        out->seg[0].ticks = w;
        out->seg[0].level = lvl_active;
        out->seg[1].ticks = per - w;
        out->seg[1].level = lvl_idle;
        out->nseg = 2;
        /* RMT : loop_count est le nombre TOTAL de transmissions (rmt_tx.c :
         * 1 = pas de boucle). Avec count - 1, un TRAIN de N impulsions n'en
         * produisait que N - 1 (constaté sur capture : 19 pour 20). */
        out->loop_count = (int)c->count;
        out->period_ticks = per;
        return TG_OK;

    default:
        return TG_E_SYNTAX;
    }
}

/* ---- Symboles -------------------------------------------------------- */

typedef struct {
    const tg_segment *segs;
    size_t nseg;
    size_t si;
    uint32_t rem;
    uint8_t lvl;
} chunk_iter;

/* Prochain morceau d'au plus TG_RMT_MAX_TICKS ticks, de même niveau. */
static int next_chunk(chunk_iter *it, uint16_t *dur, uint8_t *lvl) {
    uint32_t take;
    while (it->rem == 0) {
        if (it->si >= it->nseg) return 0;
        it->rem = it->segs[it->si].ticks;
        it->lvl = it->segs[it->si].level ? 1u : 0u;
        it->si++;
    }
    take = it->rem > TG_RMT_MAX_TICKS ? TG_RMT_MAX_TICKS : it->rem;
    it->rem -= take;
    *dur = (uint16_t)take;
    *lvl = it->lvl;
    return 1;
}

size_t tg_build_symbols(const tg_segment *segs, size_t nseg, tg_symbol *out, size_t cap) {
    chunk_iter it;
    size_t n = 0;
    uint16_t d0 = 0, d1 = 0;
    uint8_t l0 = 0, l1 = 0;

    if (!segs || !out) return 0;
    it.segs = segs;
    it.nseg = nseg;
    it.si = 0;
    it.rem = 0;
    it.lvl = 0;

    for (;;) {
        if (!next_chunk(&it, &d0, &l0)) break;
        if (n >= cap) return 0;
        if (next_chunk(&it, &d1, &l1)) {
            out[n].dur0 = d0;
            out[n].lvl0 = l0;
            out[n].dur1 = d1;
            out[n].lvl1 = l1;
            n++;
        } else {
            /* Nombre impair de morceaux : la demi-seconde à durée nulle
             * termine la trame. */
            out[n].dur0 = d0;
            out[n].lvl0 = l0;
            out[n].dur1 = 0;
            out[n].lvl1 = 0;
            return n + 1;
        }
    }
    if (n == 0) return 0;
    if (n >= cap) return 0;
    out[n].dur0 = 0;
    out[n].lvl0 = 0;
    out[n].dur1 = 0;
    out[n].lvl1 = 0;
    return n + 1;
}

tg_err tg_check_loop_fit(const tg_pattern *p, size_t nsym) {
    if (p->loop_count != 0 && nsym > TG_LOOP_MAX_SYMBOLS) return TG_E_TOO_LONG;
    return TG_OK;
}
