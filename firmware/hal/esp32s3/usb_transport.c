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

/* Loops because tinyusb_cdcacm_write_queue() only queues up to whatever
 * currently fits in the TX ring buffer (CONFIG_TINYUSB_CDC_TX_BUFSIZE,
 * 512 bytes by default) and silently accepts less than asked -- a large
 * response (DOWNLOAD_PROGRAM, GET_LOG) would otherwise be truncated on
 * the wire without either side noticing. */
static void usb_write_all(const uint8_t *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        size_t queued = tinyusb_cdcacm_write_queue(TINYUSB_CDC_ACM_0, data + sent, len - sent);
        sent += queued;
        /* Blocking flush is fine here: this runs on the TinyUSB task
         * (Core 0, comms), never on the engine's task/ISR (Core 1), so it
         * can never introduce scheduler jitter (docs/08 §core-pinning). */
        tinyusb_cdcacm_write_flush(TINYUSB_CDC_ACM_0, pdMS_TO_TICKS(100));
        if (queued == 0) {
            /* Host isn't draining the TX buffer (not reading, or
             * disconnected) -- give up rather than spin on a dead link. */
            break;
        }
    }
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

void usb_transport_init(tf_device_t *dev) {
    s_dev = dev;
    s_rx_len = 0;

    tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG();
    /* The component's own default pins its task to Core 1 in multicore
     * builds (tinyusb_default_config.h's TINYUSB_DEFAULT_TASK_AFFINITY) --
     * backwards for this project, where Core 1 is reserved for the
     * real-time engine (docs/08-synchronisation.md). Comms belongs on
     * Core 0. */
    tusb_cfg.task.xCoreID = 0;
    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));

    tinyusb_config_cdcacm_t cdc_cfg = {
        .cdc_port = TINYUSB_CDC_ACM_0,
        .callback_rx = on_cdc_rx,
    };
    ESP_ERROR_CHECK(tinyusb_cdcacm_init(&cdc_cfg));
}
