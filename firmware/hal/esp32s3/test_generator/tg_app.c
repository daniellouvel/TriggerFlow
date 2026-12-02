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
#include "esp_private/rmt.h"   /* rmt_get_channel_id : arrêt propre d'une boucle */
#include "hal/rmt_ll.h"
#include "soc/rmt_struct.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "soc/soc_caps.h"

#include "tg_core.h"

/* TG_LOOP_MAX_SYMBOLS suppose 48 mots par bloc et 2 blocs par canal. */
_Static_assert(SOC_RMT_MEM_WORDS_PER_CHANNEL == TG_RMT_BLOCK_WORDS,
               "taille de bloc RMT differente : revoir TG_LOOP_MAX_SYMBOLS");
_Static_assert((TG_MEM_BLOCK_SYMBOLS + TG_RMT_BLOCK_WORDS - 1u) / TG_RMT_BLOCK_WORDS == 2u,
               "TG_MEM_BLOCK_SYMBOLS doit donner 2 blocs");

#define TG_IDLE_LEVEL (CONFIG_TF_TG_IDLE_HIGH ? 1u : 0u)

typedef enum { TG_STATE_IDLE = 0, TG_STATE_RUNNING } tg_state;

static tg_state s_state = TG_STATE_IDLE;
static tg_cmd s_cmd;                      /* dernière commande acceptée */
static uint32_t s_period_ticks;           /* période effective, si significative */
/* Durée d'une passe du motif en cours, en ticks : période (SQUARE, TRAIN)
 * ou impulsion plus repos (PULSE). Sert à attendre la fin d'une passe. */
static uint32_t s_pass_ticks;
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
/* Vrai tant qu'une transmission est en cours (ou infinie). S'il est vrai à
 * la commande suivante, la transmission est interrompue (abort_output). */
static volatile bool s_busy = false;
/* Vrai si le dernier motif lancé était en boucle (SQUARE, TRAIN). Le canal
 * est alors arrêté puis réactivé (abort_output) avant le motif suivant,
 * pour repartir d'un mode sans boucle. Chemin vérifié sur capture
 * (MIXTE D1 controle16, 2026-12-02). */
static bool s_chan_looped = false;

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
    s_busy = false;
    s_chan_looped = false;
}

/* Rappel de fin de transmission (contexte ISR). */
static IRAM_ATTR bool tg_on_tx_done(rmt_channel_handle_t chan,
                                    const rmt_tx_done_event_data_t *edata,
                                    void *user_ctx) {
    BaseType_t woken = pdFALSE;
    (void)chan;
    (void)edata;
    (void)user_ctx;
    s_busy = false;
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
            /* Fin d'un motif fini : le canal reste ouvert, la broche est déjà
             * au repos (eot_level). Rien à relâcher. */
            s_state = TG_STATE_IDLE;
            s_finite = false;
        }
        xSemaphoreGive(s_lock);
    }
}

/* Ouvre le canal RMT sur s_pin (canal, encodeur, rappel, activation), puis
 * envoie une trame au niveau de repos. Appelé au démarrage et à chaque
 * changement de broche seulement : le canal est ensuite réutilisé. */
static tg_err open_channel(void) {
    rmt_tx_channel_config_t chan_cfg = {
        .gpio_num = (gpio_num_t)s_pin,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = TG_TICK_HZ,
        .mem_block_symbols = TG_MEM_BLOCK_SYMBOLS,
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
    /* Juste après la création, la broche est à 0 jusqu'au premier démarrage
     * du RMT (bas de 116 à 145 µs, captures du 2026-12-02 sur D1). La trame
     * de repos limite ce bas au moment de l'ouverture : il reste visible
     * (environ 120 µs, puis la trame), mais au démarrage ou au changement de
     * broche, pas avant chaque commande. */
    {
        static rmt_symbol_word_t prime[2];
        rmt_transmit_config_t prime_cfg = {
            .loop_count = 0,
            .flags = { .eot_level = TG_IDLE_LEVEL },
        };
        prime[0].duration0 = TG_TICKS_PER_US;
        prime[0].level0 = TG_IDLE_LEVEL;
        prime[0].duration1 = TG_TICKS_PER_US;
        prime[0].level1 = TG_IDLE_LEVEL;
        prime[1].val = 0;
        s_busy = true;
        if (rmt_transmit(s_chan, s_enc, prime, sizeof prime, &prime_cfg) != ESP_OK ||
            rmt_tx_wait_all_done(s_chan, 100) != ESP_OK) {
            release_output();
            return TG_E_RMT;
        }
        s_busy = false;
    }
    return TG_OK;
}

/* Interrompt la transmission en cours sans supprimer le canal. Le RMT
 * revient à son niveau de repos (eot_level de la dernière trame). Supprimer
 * puis recréer le canal donnait le bas parasite de 137 µs. */
static void abort_output(void) {
    if (s_chan != NULL) {
        rmt_disable(s_chan);            /* erreur ignorée : déjà à l'arrêt */
        if (rmt_enable(s_chan) != ESP_OK) {
            release_output();
            return;
        }
    }
    s_state = TG_STATE_IDLE;
    s_finite = false;
    s_busy = false;
}

/* Attend au moins `ticks` ticks RMT (100 ns), arrondi au tick FreeRTOS
 * supérieur plus une marge. Attendre plus longtemps est sans effet : le RMT
 * est déjà arrêté au niveau de repos. */
static void wait_rmt_ticks(uint32_t ticks) {
    uint32_t ms = ticks / (TG_TICK_HZ / 1000u) + 1u;
    vTaskDelay(pdMS_TO_TICKS(ms) + 2);
}

/* Arrête le motif en cours sans couper l'impulsion en cours (STOP, ou
 * nouvelle commande pendant un motif). Décision du 2026-12-02 : un arrêt
 * immédiat laissait une impulsion tronquée (7 à 27 µs constatés), qu'une
 * carte V3 aurait comptée.
 * - Boucle (SQUARE, TRAIN) : on coupe le mode boucle du RMT. Le matériel
 *   finit la passe en cours (impulsion puis repos) et s'arrête au niveau de
 *   repos. On attend au plus une passe, puis on désactive le canal.
 * - PULSE : on attend la fin de la transmission.
 * STOP peut donc mettre jusqu'à une période (10 s au plus) à répondre. */
static void finish_output(void) {
    if (s_chan != NULL && s_busy) {
        if (s_chan_looped) {
            int id = -1;
            if (rmt_get_channel_id(s_chan, &id) == ESP_OK && id >= 0) {
                rmt_ll_tx_enable_loop(&RMT, (uint32_t)id, false);
                RMT.chnconf0[id].conf_update_chn = 1;   /* prise en compte (S3) */
                wait_rmt_ticks(s_pass_ticks);
            }
        } else {
            rmt_tx_wait_all_done(s_chan, (int)(s_pass_ticks / (TG_TICK_HZ / 1000u)) + 20);
        }
    }
    abort_output();
}

/* Déplace le canal vers une autre broche sans le recréer (le recréer donne
 * le bas de création d'environ 120 µs). L'ancienne broche est rendue au
 * GPIO, au niveau de repos. */
static tg_err switch_pin(int gpio) {
    int old = s_pin;
    finish_output();
    if (s_chan == NULL) return TG_E_RMT;
    rmt_disable(s_chan);
    gpio_set_level((gpio_num_t)gpio, TG_IDLE_LEVEL);
    if (rmt_tx_switch_gpio(s_chan, (gpio_num_t)gpio, false) != ESP_OK) {
        release_output();
        return TG_E_RMT;
    }
    gpio_set_level((gpio_num_t)old, TG_IDLE_LEVEL);
    gpio_set_direction((gpio_num_t)old, GPIO_MODE_OUTPUT);
    s_pin = gpio;
    if (rmt_enable(s_chan) != ESP_OK) {
        release_output();
        return TG_E_RMT;
    }
    return TG_OK;
}

/* Lance le motif décrit par `c`. Renvoie tg_err (TG_OK si lancé). */
static tg_err start_pattern(const tg_cmd *c) {
    tg_pattern pat;
    size_t n;
    tg_err e = tg_build_pattern(c, (uint8_t)TG_IDLE_LEVEL, &pat);
    if (e != TG_OK) return e;

    n = tg_build_symbols(pat.seg, pat.nseg, s_syms, TG_MAX_SYMBOLS);
    if (n == 0) return TG_E_TOO_LONG;
    /* Refusé avant de toucher au canal : le motif en cours continue. */
    e = tg_check_loop_fit(&pat, n);
    if (e != TG_OK) return e;

    /* Un seul canal, jamais recréé après le démarrage : le recréer donnait un
     * bas parasite de 116 à 145 µs avant le motif (captures du 2026-12-02).
     * Un motif en cours est terminé proprement (finish_output), puis le
     * canal est réutilisé, ou déplacé sur la nouvelle broche. */
    if (s_chan == NULL) {
        release_output();
        s_pin = c->gpio;
        if (open_channel() != TG_OK) return TG_E_RMT;
    } else if (s_pin != c->gpio) {
        if (switch_pin(c->gpio) != TG_OK) return TG_E_RMT;
    } else if (s_busy || s_chan_looped) {
        finish_output();
        if (s_chan == NULL) return TG_E_RMT;
    }
    s_chan_looped = (pat.loop_count != 0);
    s_pass_ticks = pat.seg[0].ticks + pat.seg[1].ticks;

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
    s_busy = true;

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
        /* Le canal reste ouvert : la commande suivante n'a pas de bas
         * parasite de création. L'impulsion en cours est terminée. */
        finish_output();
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
    /* Broches du banc au repos dès le démarrage : sans cela, une broche
     * jamais visée reste non pilotée jusqu'à sa première commande. */
    int boot_pins[16];
    size_t n_boot = 0;
    tg_err be = tg_parse_pin_list(CONFIG_TF_TG_BOOT_PINS, boot_pins, 16, &n_boot);
    if (be != TG_OK) {
        printf("TG warn boot_pins %s, list ignored\n", tg_err_reason(be));
    }
    for (size_t i = 0; i < n_boot; i++) {
        gpio_reset_pin((gpio_num_t)boot_pins[i]);
        gpio_set_level((gpio_num_t)boot_pins[i], TG_IDLE_LEVEL);
        gpio_set_direction((gpio_num_t)boot_pins[i], GPIO_MODE_OUTPUT);
    }

    gpio_reset_pin((gpio_num_t)CONFIG_TF_TG_DEFAULT_PIN);
    gpio_set_direction((gpio_num_t)CONFIG_TF_TG_DEFAULT_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)CONFIG_TF_TG_DEFAULT_PIN, TG_IDLE_LEVEL);
    s_pin = CONFIG_TF_TG_DEFAULT_PIN;

    s_lock = xSemaphoreCreateMutex();
    s_done_sem = xSemaphoreCreateBinary();

    /* Canal ouvert dès le démarrage sur la broche par défaut : le défaut de
     * création tombe ici, avant toute commande. */
    if (open_channel() != TG_OK) {
        printf("TG warn rmt_unavailable at boot\n");
    }

    printf("TG ready pin=%d idle=%u (SQUARE|PULSE|TRAIN|STOP|STATUS)\n",
           s_pin, (unsigned)TG_IDLE_LEVEL);
    xTaskCreatePinnedToCore(tg_settle_task, "tg_settle", 3072, NULL, 6, NULL, 1);
    xTaskCreatePinnedToCore(tg_console_task, "tg_console", 4096, NULL, 5, NULL, 1);
}
