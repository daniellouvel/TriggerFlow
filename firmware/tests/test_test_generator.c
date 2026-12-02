#include "test_util.h"
#include "tg_core.h"

#include <string.h>

/* Tests du générateur de signaux de test (hal/esp32s3/test_generator/).
 * Seule la logique pure est testée ici : parseur, bornes, broches, motif
 * et symboles RMT. Le pilotage RMT réel n'est pas exercé sur l'hôte. */

/* Reconstitue la forme d'onde : écrit (niveau, ticks) en ordre, retourne
 * le nombre d'entrées. Une entrée par demi-symbole non nul. */
static size_t expand(const tg_symbol *s, size_t n, uint8_t *lvl, uint32_t *tk, size_t cap) {
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i].dur0 == 0) break;
        if (k < cap) { lvl[k] = s[i].lvl0; tk[k] = s[i].dur0; } k++;
        if (s[i].dur1 == 0) break;
        if (k < cap) { lvl[k] = s[i].lvl1; tk[k] = s[i].dur1; } k++;
    }
    return k;
}

/* Somme de toutes les durées (les terminateurs à 0 ne comptent pas). */
static uint32_t total_ticks(const tg_symbol *s, size_t n) {
    uint32_t t = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i].dur0 == 0) break;
        t += s[i].dur0;
        t += s[i].dur1;
    }
    return t;
}

static int is_valid_symbols(const tg_symbol *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (s[i].dur0 > TG_RMT_MAX_TICKS || s[i].dur1 > TG_RMT_MAX_TICKS) return 0;
    }
    return 1;
}

static tg_symbol s_buf[TG_MAX_SYMBOLS];

void test_test_generator(TestResult *r) {
    tg_cmd c;
    tg_pattern p;
    uint8_t lv[64]; uint32_t tk[64];

    /* --- Commandes valides --- */
    TF_CHECK(r, tg_parse_line("SQUARE 10000 4\n", &c) == TG_OK);
    TF_CHECK(r, c.kind == TG_CMD_SQUARE && c.freq_hz == 10000u && c.gpio == 4);
    TF_CHECK(r, tg_parse_line("square 1000 4", &c) == TG_OK && c.kind == TG_CMD_SQUARE);
    TF_CHECK(r, tg_parse_line("PULSE 100 4\r\n", &c) == TG_OK);
    TF_CHECK(r, c.kind == TG_CMD_PULSE && c.width_us == 100u && c.gpio == 4);
    TF_CHECK(r, tg_parse_line("TRAIN 100 10000 50 4", &c) == TG_OK);
    TF_CHECK(r, c.kind == TG_CMD_TRAIN && c.width_us == 100u && c.period_us == 10000u
                && c.count == 50u && c.gpio == 4);
    TF_CHECK(r, tg_parse_line("STOP", &c) == TG_OK && c.kind == TG_CMD_STOP);
    TF_CHECK(r, tg_parse_line("STATUS\n", &c) == TG_OK && c.kind == TG_CMD_STATUS);
    TF_CHECK(r, tg_parse_line("  PULSE\t100   4  ", &c) == TG_OK);

    /* --- Lignes à ignorer / mauvaise forme --- */
    TF_CHECK(r, tg_parse_line("", &c) == TG_E_EMPTY);
    TF_CHECK(r, tg_parse_line("   \r\n", &c) == TG_E_EMPTY);
    TF_CHECK(r, tg_parse_line("FOO 1 2", &c) == TG_E_UNKNOWN);
    TF_CHECK(r, tg_parse_line("SQUARE 10000", &c) == TG_E_SYNTAX);
    TF_CHECK(r, tg_parse_line("SQUARE 10000 4 5", &c) == TG_E_SYNTAX);
    TF_CHECK(r, tg_parse_line("STOP 4", &c) == TG_E_SYNTAX);
    TF_CHECK(r, tg_parse_line("TRAIN 100 10000 4", &c) == TG_E_SYNTAX);
    TF_CHECK(r, tg_parse_line("PULSE 1a0 4", &c) == TG_E_NUMBER);
    TF_CHECK(r, tg_parse_line("PULSE -5 4", &c) == TG_E_NUMBER);
    TF_CHECK(r, tg_parse_line("PULSE 1.5 4", &c) == TG_E_NUMBER);
    TF_CHECK(r, tg_parse_line("PULSE 99999999999999999999 4", &c) == TG_E_WIDTH);

    /* --- Bornes des paramètres --- */
    TF_CHECK(r, tg_parse_line("SQUARE 0 4", &c) == TG_E_FREQ);
    TF_CHECK(r, tg_parse_line("SQUARE 500001 4", &c) == TG_E_FREQ);
    TF_CHECK(r, tg_parse_line("SQUARE 500000 4", &c) == TG_OK);
    TF_CHECK(r, tg_parse_line("PULSE 0 4", &c) == TG_E_WIDTH);
    TF_CHECK(r, tg_parse_line("PULSE 1 4", &c) == TG_OK);
    TF_CHECK(r, tg_parse_line("PULSE 10000001 4", &c) == TG_E_WIDTH);
    TF_CHECK(r, tg_parse_line("PULSE 10000000 4", &c) == TG_OK);
    TF_CHECK(r, tg_parse_line("TRAIN 100 100 5 4", &c) == TG_E_PERIOD_WIDTH);
    TF_CHECK(r, tg_parse_line("TRAIN 100 99 5 4", &c) == TG_E_PERIOD_WIDTH);
    TF_CHECK(r, tg_parse_line("TRAIN 100 101 5 4", &c) == TG_OK);
    TF_CHECK(r, tg_parse_line("TRAIN 0 10000 5 4", &c) == TG_E_WIDTH);
    TF_CHECK(r, tg_parse_line("TRAIN 100 0 5 4", &c) == TG_E_PERIOD);
    TF_CHECK(r, tg_parse_line("TRAIN 100 10000 0 4", &c) == TG_E_COUNT);
    TF_CHECK(r, tg_parse_line("TRAIN 100 10000 1000001 4", &c) == TG_E_COUNT);
    TF_CHECK(r, tg_parse_line("TRAIN 100 10000 1000000 4", &c) == TG_OK);

    /* --- Broches --- */
    TF_CHECK(r, tg_parse_line("PULSE 100 49", &c) == TG_E_PIN_RANGE);
    TF_CHECK(r, tg_parse_line("PULSE 100 22", &c) == TG_E_PIN_RANGE);
    TF_CHECK(r, tg_parse_line("PULSE 100 25", &c) == TG_E_PIN_RANGE);
    TF_CHECK(r, tg_parse_line("PULSE 100 0", &c) == TG_E_PIN_FORBIDDEN);
    TF_CHECK(r, tg_parse_line("PULSE 100 3", &c) == TG_E_PIN_FORBIDDEN);
    TF_CHECK(r, tg_parse_line("PULSE 100 19", &c) == TG_E_PIN_FORBIDDEN);
    TF_CHECK(r, tg_parse_line("PULSE 100 20", &c) == TG_E_PIN_FORBIDDEN);
    TF_CHECK(r, tg_parse_line("PULSE 100 35", &c) == TG_E_PIN_FORBIDDEN);
    TF_CHECK(r, tg_parse_line("PULSE 100 36", &c) == TG_E_PIN_FORBIDDEN);
    TF_CHECK(r, tg_parse_line("PULSE 100 37", &c) == TG_E_PIN_FORBIDDEN);
    TF_CHECK(r, tg_parse_line("PULSE 100 45", &c) == TG_E_PIN_FORBIDDEN);
    TF_CHECK(r, tg_parse_line("PULSE 100 46", &c) == TG_E_PIN_FORBIDDEN);
    TF_CHECK(r, tg_parse_line("PULSE 100 4", &c) == TG_OK);
    TF_CHECK(r, tg_parse_line("SQUARE 1000 48", &c) == TG_OK);
    TF_CHECK(r, tg_parse_line("SQUARE 1000 -1", &c) == TG_E_NUMBER);

    /* --- Liste des broches au démarrage (CONFIG_TF_TG_BOOT_PINS) --- */
    {
        int pl[4];
        size_t n = 99;
        TF_CHECK(r, tg_parse_pin_list("4,5", pl, 4, &n) == TG_OK && n == 2 && pl[0] == 4 && pl[1] == 5);
        TF_CHECK(r, tg_parse_pin_list(" 4 , 48 ", pl, 4, &n) == TG_OK && n == 2 && pl[1] == 48);
        TF_CHECK(r, tg_parse_pin_list("4 5", pl, 4, &n) == TG_OK && n == 2);
        TF_CHECK(r, tg_parse_pin_list("", pl, 4, &n) == TG_OK && n == 0);
        TF_CHECK(r, tg_parse_pin_list(NULL, pl, 4, &n) == TG_OK && n == 0);
        TF_CHECK(r, tg_parse_pin_list("4,0", pl, 4, &n) == TG_E_PIN_FORBIDDEN && n == 0);
        TF_CHECK(r, tg_parse_pin_list("4,43", pl, 4, &n) == TG_E_PIN_FORBIDDEN && n == 0);
        TF_CHECK(r, tg_parse_pin_list("23", pl, 4, &n) == TG_E_PIN_RANGE && n == 0);
        TF_CHECK(r, tg_parse_pin_list("49", pl, 4, &n) == TG_E_PIN_RANGE && n == 0);
        TF_CHECK(r, tg_parse_pin_list("99999999999", pl, 4, &n) == TG_E_PIN_RANGE && n == 0);
        TF_CHECK(r, tg_parse_pin_list("4;5", pl, 4, &n) == TG_E_NUMBER && n == 0);
        TF_CHECK(r, tg_parse_pin_list("-4", pl, 4, &n) == TG_E_NUMBER && n == 0);
        TF_CHECK(r, tg_parse_pin_list("4a", pl, 4, &n) == TG_E_NUMBER && n == 0);
        TF_CHECK(r, tg_parse_pin_list("4,5,6,7,8", pl, 4, &n) == TG_E_TOO_LONG && n == 0);
    }

    /* --- Motif en boucle : doit tenir dans la mémoire du canal RMT --- */
    {
        static const struct { const char *cmd; tg_err attendu; } cas[] = {
            { "SQUARE 500000 4", TG_OK },
            { "SQUARE 2 4", TG_OK },              /* demi-période 250 ms : 78 symboles */
            { "SQUARE 1 4", TG_E_TOO_LONG },      /* 500 ms : 154 symboles */
            { "TRAIN 100 600000 3 4", TG_OK },    /* 93 symboles */
            { "TRAIN 100 700000 3 4", TG_E_TOO_LONG },
            { "TRAIN 2000000 3000000 3 4", TG_E_TOO_LONG },  /* capture du 2026-12-02 */
            { "TRAIN 1000 2000 1000 4", TG_OK },
            { "PULSE 10000000 4", TG_OK },        /* pas de boucle : pas de limite */
        };
        for (size_t i = 0; i < sizeof cas / sizeof cas[0]; i++) {
            size_t n;
            TF_CHECK(r, tg_parse_line(cas[i].cmd, &c) == TG_OK);
            TF_CHECK(r, tg_build_pattern(&c, 1, &p) == TG_OK);
            n = tg_build_symbols(p.seg, p.nseg, s_buf, TG_MAX_SYMBOLS);
            TF_CHECK(r, n > 0);
            TF_CHECK(r, tg_check_loop_fit(&p, n) == cas[i].attendu);
        }
        /* Limite exacte : 95 symboles passent, 96 non. */
        p.loop_count = -1;
        TF_CHECK(r, tg_check_loop_fit(&p, TG_LOOP_MAX_SYMBOLS) == TG_OK);
        TF_CHECK(r, tg_check_loop_fit(&p, TG_LOOP_MAX_SYMBOLS + 1u) == TG_E_TOO_LONG);
        p.loop_count = 0;
        TF_CHECK(r, tg_check_loop_fit(&p, TG_MAX_SYMBOLS) == TG_OK);
    }

    /* Carte complète : valides exactement ceux hors liste. */
    {
        int valid = 0;
        for (int g = 0; g <= 48; g++) {
            if (tg_check_pin(g) == TG_OK) valid++;
        }
        /* 0..48 = 49 broches ; absentes 22-25 (4) ; interdites 0,3,19,20,
         * 26-37 (12), 43,44,45,46 (4) : 49-4-2-2-12-4 = 25 restent,
         * dont 0 et 3 déjà comptés comme interdites. */
        TF_CHECK(r, valid == 25);
        TF_CHECK(r, tg_check_pin(4) == TG_OK);
        TF_CHECK(r, tg_check_pin(-1) == TG_E_PIN_RANGE);
        TF_CHECK(r, tg_check_pin(49) == TG_E_PIN_RANGE);
    }

    /* --- Motif SQUARE --- */
    /* 10 kHz, repos haut : 1000 ticks de 100 ns, 500 actif (bas) + 500 repos (haut). */
    TF_CHECK(r, tg_parse_line("SQUARE 10000 4", &c) == TG_OK);
    TF_CHECK(r, tg_build_pattern(&c, 1, &p) == TG_OK);
    TF_CHECK(r, p.period_ticks == 1000u);
    TF_CHECK(r, p.seg[0].ticks == 500u && p.seg[0].level == 0u);
    TF_CHECK(r, p.seg[1].ticks == 500u && p.seg[1].level == 1u);
    TF_CHECK(r, p.loop_count == -1);
    /* Niveau de fin = niveau de repos, dans les deux polarités. */
    TF_CHECK(r, p.eot_level == 1);
    TF_CHECK(r, tg_build_pattern(&c, 0, &p) == TG_OK && p.eot_level == 0);
    TF_CHECK(r, tg_build_pattern(&c, 1, &p) == TG_OK);
    {
        size_t n = tg_build_symbols(p.seg, p.nseg, s_buf, TG_MAX_SYMBOLS);
        TF_CHECK(r, n == 2);                 /* 2 demi-cycles -> 1 symbole + terminateur */
        TF_CHECK(r, is_valid_symbols(s_buf, n));
        TF_CHECK(r, s_buf[0].dur0 == 500 && s_buf[0].lvl0 == 0);
        TF_CHECK(r, s_buf[0].dur1 == 500 && s_buf[0].lvl1 == 1);
        TF_CHECK(r, s_buf[1].dur0 == 0);     /* terminateur */
    }

    /* 100 kHz : exactement 50 / 50 à 100 ns près, pas d'arrondi. */
    TF_CHECK(r, tg_parse_line("SQUARE 100000 4", &c) == TG_OK);
    TF_CHECK(r, tg_build_pattern(&c, 0, &p) == TG_OK);
    TF_CHECK(r, p.period_ticks == 100u);
    TF_CHECK(r, p.seg[0].ticks == 50u && p.seg[1].ticks == 50u);
    TF_CHECK(r, p.seg[0].level == 1u);       /* repos bas -> actif haut */

    /* 1 kHz */
    TF_CHECK(r, tg_parse_line("SQUARE 1000 4", &c) == TG_OK);
    TF_CHECK(r, tg_build_pattern(&c, 1, &p) == TG_OK);
    TF_CHECK(r, p.period_ticks == 10000u && p.seg[0].ticks == 5000u);

    /* 30 kHz : 1e7/30000 = 333,3 ticks -> arrondi 333 -> rendu pair 334. */
    TF_CHECK(r, tg_parse_line("SQUARE 30000 4", &c) == TG_OK);
    TF_CHECK(r, tg_build_pattern(&c, 1, &p) == TG_OK);
    TF_CHECK(r, p.period_ticks == 334u);
    TF_CHECK(r, p.seg[0].ticks == p.seg[1].ticks);  /* rapport cyclique 50 % exact */

    /* --- Motif PULSE 100 µs --- */
    TF_CHECK(r, tg_parse_line("PULSE 100 4", &c) == TG_OK);
    TF_CHECK(r, tg_build_pattern(&c, 1, &p) == TG_OK);
    TF_CHECK(r, p.seg[0].ticks == 1000u && p.seg[0].level == 0u);
    TF_CHECK(r, p.seg[1].ticks == 10u && p.seg[1].level == 1u);
    TF_CHECK(r, p.loop_count == 0);
    {
        size_t n = tg_build_symbols(p.seg, p.nseg, s_buf, TG_MAX_SYMBOLS);
        TF_CHECK(r, n == 2);
        size_t k = expand(s_buf, n, lv, tk, 64);
        TF_CHECK(r, k == 2);
        TF_CHECK(r, k == 2 && tk[0] == 1000u && lv[0] == 0u);
        TF_CHECK(r, k == 2 && tk[1] == 10u && lv[1] == 1u);
    }

    /* --- Motif TRAIN : 100 µs toutes les 10 ms, 50 fois --- */
    TF_CHECK(r, tg_parse_line("TRAIN 100 10000 50 4", &c) == TG_OK);
    TF_CHECK(r, tg_build_pattern(&c, 1, &p) == TG_OK);
    TF_CHECK(r, p.period_ticks == 100000u);
    TF_CHECK(r, p.seg[0].ticks == 1000u && p.seg[1].ticks == 99000u);
    TF_CHECK(r, p.loop_count == 50);         /* 50 trames au total (loop_count = total RMT) */

    /* --- Découpage des longues durées --- */
    /* Pulse 10 s = 1e8 ticks : doit tenir dans le tampon, durée totale exacte. */
    TF_CHECK(r, tg_parse_line("PULSE 10000000 4", &c) == TG_OK);
    TF_CHECK(r, tg_build_pattern(&c, 1, &p) == TG_OK);
    {
        size_t n = tg_build_symbols(p.seg, p.nseg, s_buf, TG_MAX_SYMBOLS);
        TF_CHECK(r, n > 0 && n <= TG_MAX_SYMBOLS);
        TF_CHECK(r, is_valid_symbols(s_buf, n));
        TF_CHECK(r, total_ticks(s_buf, n) == 100000010u);
    }
    /* Capacité insuffisante : 0, pas de dépassement. */
    {
        size_t n = tg_build_symbols(p.seg, p.nseg, s_buf, 10);
        TF_CHECK(r, n == 0);
    }
    /* Aucun tick demandé : 0. */
    {
        tg_segment z[1] = { { 0u, 1u } };
        TF_CHECK(r, tg_build_symbols(z, 1, s_buf, TG_MAX_SYMBOLS) == 0);
    }
    /* Nombre impair de morceaux : terminaison dans la seconde moitié. */
    {
        tg_segment odd[1] = { { 7u, 1u } };
        size_t n = tg_build_symbols(odd, 1, s_buf, TG_MAX_SYMBOLS);
        TF_CHECK(r, n == 1 && s_buf[0].dur0 == 7 && s_buf[0].dur1 == 0);
    }

    TF_CHECK(r, strcmp(tg_err_reason(TG_E_PIN_FORBIDDEN), "pin_forbidden") == 0);
    TF_CHECK(r, strcmp(tg_err_reason(TG_E_PERIOD_WIDTH), "period_not_above_width") == 0);
}
