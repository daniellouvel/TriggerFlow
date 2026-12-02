/*
 * Générateur de signaux de test, application ESP-IDF (CONFIG_TF_TEST_GENERATOR).
 * Pilote un canal RMT TX sur la broche demandée, par commandes texte sur la
 * console UART0 (115200 bauds). Logique de commande et bornes : tg_core.c.
 */

#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "tg_core.h"

#define TG_IDLE_LEVEL (CONFIG_TF_TG_IDLE_HIGH ? 1u : 0u)

typedef enum { TG_STATE_IDLE = 0, TG_STATE_RUNNING } tg_state;

static tg_state s_state = TG_STATE_IDLE;
static tg_cmd s_cmd;                      /* dernière commande acceptée */
static uint32_t s_period_ticks;           /* période effective, si significative */
static int s_pin = -1;                    /* broche actuellement pilotée */

static rmt_channel_handle_t s_chan = NULL;
static rmt_encoder_handle_t s_enc = NULL;

/* Repos final des motifs finis (option B). Le rappel de fin de transmission
 * (ISR) signale s_done_sem ; la tâche de règlement remet la broche au repos
 * par le GPIO. s_lock protège tout accès au RMT entre la console et cette
 * tâche. s_finite : le motif courant est fini (pas de boucle infinie). */
static SemaphoreHandle_t s_lock;
static SemaphoreHandle_t s_done_sem;
static volatile bool s_done_flag = false;
static bool s_finite = false;

/* Tampons statiques : rmt_transmit() est asynchrone, le contenu doit
 * rester valide jusqu'à la fin de la transmission. */
static tg_symbol s_syms[TG_MAX_SYMBOLS];
static rmt_symbol_word_t s_words[TG_MAX_SYMBOLS];

/* Arrête le RMT, rend la broche au repos. Idempotent. */
static void release_output(void) {
    if (s_chan != NULL) {
        rmt_disable(s_chan);            /* erreur ignorée : déjà désactivé */
        rmt_del_channel(s_chan);
        s_chan = NULL;
    }
    if (s_enc != NULL) {
        rmt_del_encoder(s_enc);
        s_enc = NULL;
    }
    if (s_pin >= 0) {
        gpio_reset_pin((gpio_num_t)s_pin);
        gpio_set_direction((gpio_num_t)s_pin, GPIO_MODE_OUTPUT);
        gpio_set_level((gpio_num_t)s_pin, TG_IDLE_LEVEL);
    }
    s_state = TG_STATE_IDLE;
    s_finite = false;
}

/* Rappel de fin de transmission (contexte ISR). */
static IRAM_ATTR bool tg_on_tx_done(rmt_channel_handle_t chan,
                                    const rmt_tx_done_event_data_t *edata,
                                    void *user_ctx) {
    BaseType_t woken = pdFALSE;
    (void)chan;
    (void)edata;
    (void)user_ctx;
    s_done_flag = true;
    xSemaphoreGiveFromISR(s_done_sem, &woken);
    return woken == pdTRUE;
}

/* Tâche de règlement : attend la fin d'un motif fini, puis remet la broche
 * au repos. Si une nouvelle commande ou un STOP a déjà pris la main, le
 * drapeau a été réinitialisé et rien n'est fait. */
static void tg_settle_task(void *arg) {
    (void)arg;
    for (;;) {
        xSemaphoreTake(s_done_sem, portMAX_DELAY);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (s_finite && s_done_flag) {
            release_output();
        }
        xSemaphoreGive(s_lock);
    }
}

/* Lance le motif décrit par `c`. Renvoie tg_err (TG_OK si lancé). */
static tg_err start_pattern(const tg_cmd *c) {
    tg_pattern pat;
    size_t n;
    tg_err e = tg_build_pattern(c, (uint8_t)TG_IDLE_LEVEL, &pat);
    if (e != TG_OK) return e;

    n = tg_build_symbols(pat.seg, pat.nseg, s_syms, TG_MAX_SYMBOLS);
    if (n == 0) return TG_E_TOO_LONG;

    /* Tout est validé : on libère l'ancienne sortie, puis on réserve la nouvelle. */
    release_output();
    s_pin = c->gpio;

    rmt_tx_channel_config_t chan_cfg = {
        .gpio_num = (gpio_num_t)c->gpio,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = TG_TICK_HZ,
        .mem_block_symbols = 64,
        .trans_queue_depth = 1,
        .intr_priority = 0,
        .flags = { .init_level = TG_IDLE_LEVEL, },
    };
    if (rmt_new_tx_channel(&chan_cfg, &s_chan) != ESP_OK) {
        s_chan = NULL;
        release_output();
        return TG_E_RMT;
    }

    rmt_copy_encoder_config_t enc_cfg = { };
    if (rmt_new_copy_encoder(&enc_cfg, &s_enc) != ESP_OK) {
        release_output();
        return TG_E_RMT;
    }
    rmt_tx_event_callbacks_t cbs = { .on_trans_done = tg_on_tx_done };
    if (rmt_tx_register_event_callbacks(s_chan, &cbs, NULL) != ESP_OK) {
        release_output();
        return TG_E_RMT;
    }
    if (rmt_enable(s_chan) != ESP_OK) {
        release_output();
        return TG_E_RMT;
    }

    for (size_t i = 0; i < n; i++) {
        s_words[i].duration0 = s_syms[i].dur0;
        s_words[i].level0 = s_syms[i].lvl0;
        s_words[i].duration1 = s_syms[i].dur1;
        s_words[i].level1 = s_syms[i].lvl1;
    }

    /* Motif fini : le repos final est pris en charge par tg_settle_task,
     * après le rappel de fin. Motif infini (SQUARE) : rien à régler. */
    s_done_flag = false;
    s_finite = (pat.loop_count >= 0);

    /* eot_level = niveau de repos : sans cela le driver laisse la broche à 0
     * après le motif (H1, confirmé par la lecture de rmt_tx.c). */
    rmt_transmit_config_t tx_cfg = {
        .loop_count = pat.loop_count,
        .flags = { .eot_level = pat.eot_level },
    };
    if (rmt_transmit(s_chan, s_enc, s_words, n * sizeof(rmt_symbol_word_t), &tx_cfg) != ESP_OK) {
        release_output();
        return TG_E_RMT;
    }

    s_cmd = *c;
    s_period_ticks = pat.period_ticks;
    s_state = TG_STATE_RUNNING;
    return TG_OK;
}

static const char *mode_name(void) {
    if (s_state == TG_STATE_IDLE) return "IDLE";
    switch (s_cmd.kind) {
    case TG_CMD_SQUARE: return "SQUARE";
    case TG_CMD_PULSE:  return "PULSE";
    case TG_CMD_TRAIN:  return "TRAIN";
    default:            return "IDLE";
    }
}

static void reply_status(void) {
    if (s_state == TG_STATE_RUNNING && s_cmd.kind == TG_CMD_SQUARE) {
        double eff = (double)TG_TICK_HZ / (double)s_period_ticks;
        printf("OK mode=%s pin=%d idle=%u freq_hz=%lu eff_hz=%.3f\n",
               mode_name(), s_pin, (unsigned)TG_IDLE_LEVEL,
               (unsigned long)s_cmd.freq_hz, eff);
    } else if (s_state == TG_STATE_RUNNING && s_cmd.kind == TG_CMD_TRAIN) {
        printf("OK mode=%s pin=%d idle=%u width_us=%lu period_us=%lu count=%lu\n",
               mode_name(), s_pin, (unsigned)TG_IDLE_LEVEL,
               (unsigned long)s_cmd.width_us, (unsigned long)s_cmd.period_us,
               (unsigned long)s_cmd.count);
    } else if (s_state == TG_STATE_RUNNING) {
        printf("OK mode=%s pin=%d idle=%u width_us=%lu\n",
               mode_name(), s_pin, (unsigned)TG_IDLE_LEVEL,
               (unsigned long)s_cmd.width_us);
    } else {
        printf("OK mode=IDLE pin=%d idle=%u\n", s_pin, (unsigned)TG_IDLE_LEVEL);
    }
}

static void handle_line(const char *line) {
    tg_cmd c;
    tg_err e = tg_parse_line(line, &c);
    if (e == TG_E_EMPTY) return;
    if (e != TG_OK) {
        printf("ERR %s\n", tg_err_reason(e));
        return;
    }
    switch (c.kind) {
    case TG_CMD_STOP:
        release_output();
        printf("OK\n");
        return;
    case TG_CMD_STATUS:
        reply_status();
        return;
    case TG_CMD_SQUARE:
    case TG_CMD_PULSE:
    case TG_CMD_TRAIN:
        e = start_pattern(&c);
        if (e == TG_OK) printf("OK\n");
        else printf("ERR %s\n", tg_err_reason(e));
        return;
    default:
        printf("ERR unknown_command\n");
        return;
    }
}

/* Une seule tâche, sur le cœur 1 (demande de la campagne de calibrage).
 *
 * Lecture caractère par caractère, accumulée jusqu'au '\n'. L'ancienne
 * version utilisait fgets() : sur l'UART, fgets() peut rendre une ligne
 * partielle (sans '\n') quand les octets arrivent en plusieurs paquets,
 * ce qui produisait un faux "ERR line_too_long" suivi d'un vidage des
 * octets de la commande suivante. Un EOF transitoire ne termine plus
 * la ligne : on attend la suite. */
static void tg_console_task(void *arg) {
    static char line[TG_LINE_MAX];
    size_t len = 0;
    int too_long = 0;
    unsigned chars_since_yield = 0;
    (void)arg;
    for (;;) {
        int ch = fgetc(stdin);
        if (ch == EOF) {
            clearerr(stdin);
            /* Un tick complet : avec CONFIG_FREERTOS_HZ=100, pdMS_TO_TICKS(5)
             * et pdMS_TO_TICKS(1) valent 0 et ne cèdent pas le cœur. */
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        /* Cède le cœur régulièrement : un flux continu (bruit de ligne à la
         * fermeture du port) sans pause affamait IDLE1 et déclenchait le
         * watchdog de tâche (constaté 2026-12-02). */
        if (++chars_since_yield >= 16) {
            chars_since_yield = 0;
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        if (ch == '\r') {
            continue;
        }
        /* Octets de bruit (hors ASCII imprimable) : ignorés. */
        if ((ch < 0x20 && ch != '\t') || ch > 0x7E) {
            if (ch != '\n') continue;
        }
        if (ch == '\n') {
            if (too_long) {
                printf("ERR line_too_long\n");
            } else {
                line[len] = '\0';
                xSemaphoreTake(s_lock, portMAX_DELAY);
                handle_line(line);
                xSemaphoreGive(s_lock);
            }
            len = 0;
            too_long = 0;
            fflush(stdout);
            continue;
        }
        if (len < TG_LINE_MAX - 1) {
            line[len++] = (char)ch;
        } else {
            too_long = 1;
        }
    }
}

void app_main(void) {
    gpio_reset_pin((gpio_num_t)CONFIG_TF_TG_DEFAULT_PIN);
    gpio_set_direction((gpio_num_t)CONFIG_TF_TG_DEFAULT_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)CONFIG_TF_TG_DEFAULT_PIN, TG_IDLE_LEVEL);
    s_pin = CONFIG_TF_TG_DEFAULT_PIN;

    s_lock = xSemaphoreCreateMutex();
    s_done_sem = xSemaphoreCreateBinary();

    printf("TG ready pin=%d idle=%u (SQUARE|PULSE|TRAIN|STOP|STATUS)\n",
           s_pin, (unsigned)TG_IDLE_LEVEL);
    xTaskCreatePinnedToCore(tg_settle_task, "tg_settle", 3072, NULL, 6, NULL, 1);
    xTaskCreatePinnedToCore(tg_console_task, "tg_console", 4096, NULL, 5, NULL, 1);
}
