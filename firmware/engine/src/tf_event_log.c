#include "tf_event_log.h"
#include <string.h>

/* Deux mémoires, alimentées par le même tf_log_push() :
 *  - le journal à vider (GET_LOG, l'éditeur) : g_buffer ;
 *  - les derniers événements (PEEK_LOG, la page web) : g_recent, jamais vidé
 *    par GET_LOG. L'éditeur, connecté, vide le journal chaque seconde : sans
 *    cette seconde mémoire, la page ne verrait presque rien (2026-11-14). */
static tf_log_event_t g_buffer[TF_LOG_CAPACITY];
static size_t g_head;  /* index of the oldest entry */
static size_t g_count; /* number of valid entries, <= TF_LOG_CAPACITY */
static uint32_t g_dropped; /* overwritten before being drained */

static tf_log_event_t g_recent[TF_LOG_RECENT_CAPACITY];
static size_t g_recent_head; /* index of the oldest entry */
static size_t g_recent_count;

void tf_log_reset(void) {
    memset(g_buffer, 0, sizeof(g_buffer));
    g_head = 0;
    g_count = 0;
    g_dropped = 0;
    memset(g_recent, 0, sizeof(g_recent));
    g_recent_head = 0;
    g_recent_count = 0;
}

uint32_t tf_log_take_dropped(void) {
    uint32_t n = g_dropped;
    g_dropped = 0;
    return n;
}

void tf_log_push(tf_log_kind_t kind, uint32_t tick, uint16_t channel, uint32_t value) {
    tf_log_event_t ev = {.tick = tick, .kind = kind, .channel = channel, .value = value};

    size_t write_index = (g_head + g_count) % TF_LOG_CAPACITY;
    g_buffer[write_index] = ev;
    if (g_count < TF_LOG_CAPACITY) {
        g_count++;
    } else {
        g_head = (g_head + 1) % TF_LOG_CAPACITY; /* overwrite oldest, drop it */
        g_dropped++;
    }

    size_t recent_index = (g_recent_head + g_recent_count) % TF_LOG_RECENT_CAPACITY;
    g_recent[recent_index] = ev;
    if (g_recent_count < TF_LOG_RECENT_CAPACITY) {
        g_recent_count++;
    } else {
        g_recent_head = (g_recent_head + 1) % TF_LOG_RECENT_CAPACITY;
    }
}

size_t tf_log_peek_recent(tf_log_event_t *out, size_t max) {
    size_t n = g_recent_count < max ? g_recent_count : max;
    size_t first = g_recent_count - n; /* skip the older entries we don't return */
    for (size_t i = 0; i < n; i++) {
        out[i] = g_recent[(g_recent_head + first + i) % TF_LOG_RECENT_CAPACITY];
    }
    return n; /* nothing is removed: the editor's drain and this peek are independent */
}

size_t tf_log_drain(tf_log_event_t *out, size_t max) {
    size_t n = g_count < max ? g_count : max;
    for (size_t i = 0; i < n; i++) {
        out[i] = g_buffer[(g_head + i) % TF_LOG_CAPACITY];
    }
    /* Remove only what was copied: entries beyond `max` stay for the next
     * drain (GET_LOG reads 32 at a time out of 64). */
    g_head = (g_head + n) % TF_LOG_CAPACITY;
    g_count -= n;
    return n;
}
