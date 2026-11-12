#include "tf_event_log.h"
#include <string.h>

static tf_log_event_t g_buffer[TF_LOG_CAPACITY];
static size_t g_head;  /* index of the oldest entry */
static size_t g_count; /* number of valid entries, <= TF_LOG_CAPACITY */
static uint32_t g_dropped; /* overwritten before being drained */

void tf_log_reset(void) {
    memset(g_buffer, 0, sizeof(g_buffer));
    g_head = 0;
    g_count = 0;
    g_dropped = 0;
}

uint32_t tf_log_take_dropped(void) {
    uint32_t n = g_dropped;
    g_dropped = 0;
    return n;
}

void tf_log_push(tf_log_kind_t kind, uint32_t tick, uint16_t channel, uint32_t value) {
    size_t write_index = (g_head + g_count) % TF_LOG_CAPACITY;
    g_buffer[write_index].tick = tick;
    g_buffer[write_index].kind = kind;
    g_buffer[write_index].channel = channel;
    g_buffer[write_index].value = value;

    if (g_count < TF_LOG_CAPACITY) {
        g_count++;
    } else {
        g_head = (g_head + 1) % TF_LOG_CAPACITY; /* overwrite oldest, drop it */
        g_dropped++;
    }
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
