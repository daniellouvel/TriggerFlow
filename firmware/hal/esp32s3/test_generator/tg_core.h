#ifndef TF_TG_CORE_H
#define TF_TG_CORE_H

/*
 * Générateur de signaux de test (docs/test_generator.md, docs/09 §9.2).
 *
 * Partie PURE C, sans ESP-IDF : analyse des commandes série, bornes des
 * paramètres, règles de broches et construction du motif RMT. Compilée et
 * testée sur l'hôte (firmware/tests/test_test_generator.c). Le pilotage du
 * périphérique RMT est dans tg_app.c, qui ne fait que consommer ces tables.
 */

#include <stddef.h>
#include <stdint.h>

/* Résolution RMT : 1 tick = 100 ns. Donne 0,1 µs sur les périodes HF
 * (un créneau 100 kHz tombe pile sur 50/50 ; 1 MHz de résolution aurait
 * arrondi une période de 33,33 µs à 33 µs). */
#define TG_TICK_HZ        10000000u
#define TG_TICKS_PER_US   10u
/* Une demi-symbole RMT porte une durée sur 15 bits. */
#define TG_RMT_MAX_TICKS  32767u

#define TG_MAX_PULSE_US   10000000u   /* 10 s, même plafond que le firmware de prod */
#define TG_MAX_FREQ_HZ    500000u     /* demi-période >= 1 µs */
#define TG_MAX_COUNT      1000000u
#define TG_MAX_GPIO       48u
#define TG_LINE_MAX       96

/* Une impulsion de 10 s = 1e8 ticks = 3053 segments de 32767 ticks, soit
 * 1527 symboles, plus le terminateur. */
#define TG_MAX_SYMBOLS    1600u

typedef enum {
    TG_CMD_INVALID = 0,
    TG_CMD_SQUARE,
    TG_CMD_PULSE,
    TG_CMD_TRAIN,
    TG_CMD_STOP,
    TG_CMD_STATUS
} tg_cmd_kind;

typedef struct {
    tg_cmd_kind kind;
    uint32_t freq_hz;    /* SQUARE */
    uint32_t width_us;   /* PULSE, TRAIN */
    uint32_t period_us;  /* TRAIN */
    uint32_t count;      /* TRAIN */
    int gpio;            /* SQUARE, PULSE, TRAIN */
} tg_cmd;

/* Raisons d'erreur. Le texte après "ERR " est tg_err_reason(). */
typedef enum {
    TG_OK = 0,
    TG_E_EMPTY,           /* ligne vide : ignorée, pas de réponse */
    TG_E_LONG,            /* ligne plus longue que TG_LINE_MAX */
    TG_E_UNKNOWN,         /* commande inconnue */
    TG_E_SYNTAX,          /* mauvais nombre d'arguments */
    TG_E_NUMBER,          /* argument numérique non entier positif */
    TG_E_PIN_RANGE,       /* broche hors plage ou inexistante sur ESP32-S3 */
    TG_E_PIN_FORBIDDEN,   /* broche réservée (boot, USB, PSRAM, flash, console) */
    TG_E_FREQ,
    TG_E_WIDTH,
    TG_E_PERIOD,
    TG_E_PERIOD_WIDTH,    /* période == largeur : signal constant, refusé */
    TG_E_COUNT,
    TG_E_TOO_LONG,        /* motif trop long pour le tampon RMT */
    TG_E_RMT,             /* allocation RMT impossible (côté app) */
} tg_err;

/* Analyse une ligne (fin de ligne tolérée). Remplit *out. */
tg_err tg_parse_line(const char *line, tg_cmd *out);

/* Règles de broches : TG_OK ou TG_E_PIN_RANGE / TG_E_PIN_FORBIDDEN. */
tg_err tg_check_pin(int gpio);

/* Liste de broches mises au repos au démarrage (CONFIG_TF_TG_BOOT_PINS),
 * ex. "4,5" ou "4 5". Chaîne vide : aucune broche. Écrit au plus cap
 * broches dans pins, leur nombre dans *n. Erreur sur la première entrée
 * invalide : TG_E_NUMBER (pas un entier), erreur de tg_check_pin, ou
 * TG_E_TOO_LONG (plus de cap broches). *n vaut alors 0. */
tg_err tg_parse_pin_list(const char *s, int *pins, size_t cap, size_t *n);

/* Texte court pour "ERR <raison>". */
const char *tg_err_reason(tg_err e);

/* ---- Motif ---------------------------------------------------------- */

typedef struct {
    uint32_t ticks;
    uint8_t level;
} tg_segment;

/* Une demi-symbole par niveau, comme rmt_symbol_word_t (copiée côté app). */
typedef struct {
    uint16_t dur0;
    uint8_t lvl0;
    uint16_t dur1;
    uint8_t lvl1;
} tg_symbol;

typedef struct {
    tg_segment seg[2];        /* un cycle : niveau actif puis repos */
    size_t nseg;
    int loop_count;           /* -1 = boucle infinie, n = nombre total de trames (RMT) */
    uint32_t period_ticks;    /* période effective (SQUARE, TRAIN), 0 sinon */
    /* Niveau de sortie après la fin de la transmission. Le driver RMT le
     * prend comme eot_level (rmt_transmit_config_t) : sans lui, la broche
     * retombe à 0 après chaque motif (rmt_tx.c, lignes 610-614 et 753). */
    uint8_t eot_level;
} tg_pattern;

/* Motif à partir d'une commande déjà validée. idle = niveau de repos (0/1).
 * Le niveau actif est l'inverse du repos. */
tg_err tg_build_pattern(const tg_cmd *c, uint8_t idle, tg_pattern *out);

/* Découpe les segments en symboles RMT (durées <= TG_RMT_MAX_TICKS), suivis
 * d'un terminateur à durée nulle. Retourne le nombre de symboles écrits,
 * 0 si la capacité cap est insuffisante ou si aucun tick n'est demandé. */
size_t tg_build_symbols(const tg_segment *segs, size_t nseg, tg_symbol *out, size_t cap);

/* Mémoire du canal RMT : TG_MEM_BLOCK_SYMBOLS demandés à la création, soit
 * 2 blocs de 48 mots sur l'ESP32-S3 (SOC_RMT_MEM_WORDS_PER_CHANNEL, vérifié
 * à la compilation dans tg_app.c). Un motif en boucle (SQUARE, TRAIN) doit
 * tenir en entier dans ces blocs, plus une marque de fin : sinon le driver
 * ESP-IDF le tronque avec un simple message, sans erreur (rmt_tx.c,
 * « can't exceed hw memory block for loop transmission »). */
#define TG_MEM_BLOCK_SYMBOLS  64u
#define TG_RMT_BLOCK_WORDS    48u
#define TG_LOOP_MAX_SYMBOLS   (2u * TG_RMT_BLOCK_WORDS - 1u)   /* 95 */

/* TG_E_TOO_LONG si le motif boucle et que ses nsym symboles (terminateur
 * compris) ne tiennent pas dans la mémoire du canal ; TG_OK sinon. PULSE ne
 * boucle pas : le driver le recharge au fil de l'eau, pas de limite ici.
 * Limites qui en découlent : SQUARE >= 2 Hz, TRAIN de période <= ~0,6 s. */
tg_err tg_check_loop_fit(const tg_pattern *p, size_t nsym);

#endif /* TF_TG_CORE_H */
