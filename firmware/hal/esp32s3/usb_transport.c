#include "usb_transport.h"
#include "tf_framing.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_cdc_acm.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include <string.h>

/*
 * The resync-on-bad-frame strategy below (drop one byte, retry) mirrors
 * pc-editor/src/protocol/serialTransport.ts's drainFrames() byte-for-byte
 * so both ends recover from a corrupted frame the same way.
 */

#define RX_BUF_CAP 2048
#define RESP_JSON_CAP 2048
#define RESP_FRAME_CAP (RESP_JSON_CAP + TF_FRAME_OVERHEAD)

static tf_device_t *s_dev;
static uint8_t s_rx_buf[RX_BUF_CAP];
static size_t s_rx_len;
static void (*s_on_dispatch)(void);

/* One-shot: CONFIG_TINYUSB_CDC_TX_BUFSIZE (4096, sdkconfig.defaults)
 * comfortably exceeds RESP_FRAME_CAP, the largest response this
 * transport ever produces, so the whole frame always fits in a single
 * queue() call -- no multi-chunk retry loop needed.
 *
 * Flush is fire-and-forget (timeout 0), never a blocking wait: found on
 * real hardware 2026-09-17 that the original version here looped,
 * calling tinyusb_cdcacm_write_flush() with a **nonzero** timeout on
 * every chunk -- exactly the anti-pattern that function's own doc
 * comment warns against ("Avoid calling this function with a timeout
 * from CDC callbacks. TinyUSB may defer endpoint flushing until
 * callback processing completes..."). We're always called from inside
 * the CDC RX callback (on_cdc_rx below), so a blocking flush there
 * can't ever complete until the callback returns -- it just stalls for
 * the full timeout, and did so silently. Short responses (GET_STATUS,
 * CONNECT) happened to need only one chunk and one flush, which is why
 * this wasn't caught until a large response (DOWNLOAD_PROGRAM) needed
 * a second one. */
static void usb_write_all(const uint8_t *data, size_t len) {
    tinyusb_cdcacm_write_queue(TINYUSB_CDC_ACM_0, data, len);
    tinyusb_cdcacm_write_flush(TINYUSB_CDC_ACM_0, 0);
}

static void dispatch_and_reply(const uint8_t *payload, size_t payload_len) {
    char resp_json[RESP_JSON_CAP];
    size_t resp_len = tf_dispatch_command(s_dev, (const char *)payload, payload_len, resp_json, sizeof(resp_json));

    uint8_t frame[RESP_FRAME_CAP];
    size_t frame_len = tf_frame_encode(frame, sizeof(frame), TF_FRAME_JSON, (const uint8_t *)resp_json, resp_len);
    if (frame_len == 0) {
        return; /* response too large for the frame buffer -- dropped, not corrupted */
    }
    usb_write_all(frame, frame_len);
    if (s_on_dispatch != NULL) {
        s_on_dispatch();
    }
}

static void drain_frames(void) {
    for (;;) {
        if (s_rx_len == 0) return;
        tf_frame_t frame;
        size_t consumed = 0;
        tf_decode_result_t result = tf_frame_decode(s_rx_buf, s_rx_len, &frame, &consumed);
        if (result == TF_DECODE_OK) {
            dispatch_and_reply(frame.payload, frame.payload_len);
            memmove(s_rx_buf, s_rx_buf + consumed, s_rx_len - consumed);
            s_rx_len -= consumed;
            continue;
        }
        if (result == TF_DECODE_INCOMPLETE) return; /* wait for more bytes */
        /* bad_stx/bad_etx/bad_crc: resync by dropping one byte (docs/04 §4.3) */
        memmove(s_rx_buf, s_rx_buf + 1, s_rx_len - 1);
        s_rx_len -= 1;
    }
}

static void on_cdc_rx(int itf, cdcacm_event_t *event) {
    (void)event;
    for (;;) {
        size_t space = sizeof(s_rx_buf) - s_rx_len;
        if (space == 0) {
            /* Buffer full with no valid frame found in it -- malformed or
             * oversized input. Drop it all and resync from empty rather
             * than wedge forever. */
            s_rx_len = 0;
            space = sizeof(s_rx_buf);
        }
        size_t got = 0;
        esp_err_t err = tinyusb_cdcacm_read((tinyusb_cdcacm_itf_t)itf, s_rx_buf + s_rx_len, space, &got);
        if (err != ESP_OK || got == 0) break;
        s_rx_len += got;
    }
    drain_frames();
}

void usb_transport_init(tf_device_t *dev, void (*on_dispatch)(void)) {
    s_dev = dev;
    s_rx_len = 0;
    s_on_dispatch = on_dispatch;

    tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG();
    /* The component's own default pins its task to Core 1 in multicore
     * builds (tinyusb_default_config.h's TINYUSB_DEFAULT_TASK_AFFINITY) --
     * backwards for this project, where Core 1 is reserved for the
     * real-time engine (docs/08-synchronisation.md). Comms belongs on
     * Core 0. */
    tusb_cfg.task.xCoreID = 0;
    /* Found on real hardware 2026-09-17: "A stack overflow in task
     * TinyUSB has been detected", specifically on DOWNLOAD_PROGRAM (the
     * largest response). on_cdc_rx() -> dispatch_and_reply() puts
     * resp_json[RESP_JSON_CAP] (2048 bytes) and frame[RESP_FRAME_CAP]
     * (~2055 bytes) on this task's own stack -- over 4KB of locals
     * alone, on top of whatever tf_dispatch_command()'s own call depth
     * needs, against the component's TINYUSB_DEFAULT_TASK_SIZE of just
     * 4096 bytes. Smaller responses (CONNECT, GET_STATUS) happened to
     * leave enough headroom to not trip the corruption check; the
     * larger one didn't. Doubled rather than trimmed the buffers, since
     * RESP_JSON_CAP is sized to the protocol's real max response, not
     * padding to remove. */
    tusb_cfg.task.size = 8192;
    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));

    tinyusb_config_cdcacm_t cdc_cfg = {
        .cdc_port = TINYUSB_CDC_ACM_0,
        .callback_rx = on_cdc_rx,
    };
    ESP_ERROR_CHECK(tinyusb_cdcacm_init(&cdc_cfg));
}
