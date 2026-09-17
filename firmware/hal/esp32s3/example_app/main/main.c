#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tf_commands.h"
#include "hal.h"
#include "hal_esp32s3.h"
#include "usb_transport.h"

/*
 * Compile-only verification of the real ESP32-S3 HAL (hal_esp32s3.c)
 * against the real ESP-IDF esp32s3 target -- written 2026-09-17, before
 * the project's ESP32-S3-DevKitC-1 arrived, so NEVER flashed or run.
 * `idf.py --preview set-target esp32s3 build` (or without --preview,
 * depending on ESP-IDF version) is the only verification this has had.
 *
 * Demonstrates the intended real integration pattern: a GPTimer one-shot
 * alarm ISR drives the scheduler (scheduler_on_timer_tick), which then
 * re-arms the next alarm via scheduler_next_wakeup() -- the "arm and
 * forget" pattern from docs/06-moteur-de-blocs.md §6.2, properly
 * hardware-interrupt-driven this time (unlike firmware/hal/esp32c3_poc/'s
 * busy-wait, which had no ISR plumbing).
 *
 * Also installs the real USB CDC transport (usb_transport.c, added
 * 2026-09-17) so a real PC editor's UPLOAD_PROGRAM/START/etc. could
 * drive `dev` over USB -- same never-run-on-real-hardware status as
 * everything else here. The UPLOAD_PROGRAM/START calls below stay
 * hardcoded regardless, purely to demonstrate the GPTimer-driven loop
 * without needing a host connected.
 *
 * Also registers a GPIO-ISR input callback for every input channel the
 * compiled program uses (same day) -- closing a real gap this demo
 * exposed: nothing in hal_esp32s3.c ever called
 * scheduler_on_input_event() before, so WAIT/PHOTOGATE/etc. blocks
 * would never have woken up on real hardware even though every mock-HAL
 * test passes. TEST_JSON's PHOTOGATE branch exists specifically to give
 * this something to register.
 */

/* Second, parallel branch (node 5/6) exists purely to give the compiled
 * graph one input channel, so hal_esp32s3_register_input_callback()
 * below has something real to register -- otherwise the loop over
 * dev.graph.channel_is_input would iterate zero times and the new
 * function would never actually get exercised, even at compile time. */
static const char *TEST_JSON =
    "{\"version\":1,\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
    "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"ms\"}},"
    "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"off\"}},"
    "{\"id\":5,\"type\":\"PHOTOGATE\",\"params\":{\"channel\":\"PHOTOGATE 1\",\"edge\":\"falling\"}},"
    "{\"id\":6,\"type\":\"END\",\"params\":{}}"
    "],\"connections\":["
    "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
    "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
    "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
    "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
    "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"in\"}}"
    "]}";

static tf_device_t dev;

static bool on_gptimer_alarm(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx);

/* Arms the GPTimer for whatever CTX_WAITING_TIMER context is due next,
 * if any. Called both after the ISR advances the scheduler and after
 * any USB command that can change what the scheduler is waiting on
 * (UPLOAD_PROGRAM/START/RESUME/... -- see usb_transport_init's
 * on_dispatch). Safe to call from either a task or an ISR:
 * hal_esp32s3_arm_alarm() only touches gptimer_set_alarm_action(), which
 * the driver documents as callable from both contexts. If nothing is
 * waiting (sequence finished, or nothing started yet), this is a no-op
 * -- no stale alarm is left armed for a program that already moved on,
 * since scheduler_next_wakeup() only reports currently-live contexts. */
static void IRAM_ATTR rearm_next_alarm(void) {
    uint32_t next_tick;
    if (scheduler_next_wakeup(&dev.scheduler, &next_tick)) {
        hal_esp32s3_arm_alarm(next_tick, on_gptimer_alarm, NULL);
    }
}

/* Runs in ISR context (GPTimer's own contract) -- see hal_esp32s3.h's
 * ISR-safety note. Advances the scheduler for whatever just became due,
 * then re-arms for whatever is due next, if anything still is. */
static bool IRAM_ATTR on_gptimer_alarm(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx) {
    (void)timer;
    (void)edata;
    (void)user_ctx;
    scheduler_on_timer_tick(&dev.scheduler, hal_now_ticks());
    rearm_next_alarm();
    return false; /* no high-priority task woken directly from here */
}

/* Runs in ISR context (gpio_isr_handler_add()'s own contract) -- see
 * hal_esp32s3.h's ISR-safety note. */
static void IRAM_ATTR on_gpio_input(uint16_t channel, void *user_ctx) {
    (void)user_ctx;
    scheduler_on_input_event(&dev.scheduler, channel);
}

void app_main(void) {
    hal_esp32s3_init();
    tf_device_init(&dev);
    usb_transport_init(&dev, rearm_next_alarm);

    char upload_cmd[768]; /* TEST_JSON grew past 512 bytes once the PHOTOGATE branch was added */
    snprintf(upload_cmd, sizeof(upload_cmd), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", TEST_JSON);
    char resp[512];
    tf_dispatch_command(&dev, upload_cmd, strlen(upload_cmd), resp, sizeof(resp));
    printf("upload: %s\n", resp);

    /* Arms a GPIO ISR for every input channel the compiled program
     * actually uses, in the edge direction it asked for
     * (channel_edge_falling) -- the real integration point for
     * scheduler_on_input_event(), which nothing called on real hardware
     * before this. */
    for (uint16_t ch = 0; ch < dev.graph.channel_count; ch++) {
        if (dev.graph.channel_is_input[ch]) {
            hal_esp32s3_register_input_callback(ch, dev.graph.channel_edge_falling[ch], on_gpio_input, NULL);
        }
    }

    const char *start_cmd = "{\"cmd\":\"START\"}";
    tf_dispatch_command(&dev, start_cmd, strlen(start_cmd), resp, sizeof(resp));
    rearm_next_alarm();

    /* The real work happens in on_gptimer_alarm() above (the engine) and
     * in usb_transport.c's RX callback (comms, its own TinyUSB task) --
     * this task just stays alive. */
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
