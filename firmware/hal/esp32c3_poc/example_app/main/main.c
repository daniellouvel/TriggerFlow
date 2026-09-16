#include <stdio.h>
#include <string.h>
#include <math.h>
#include "esp_rom_sys.h"
#include "tf_commands.h"
#include "tf_event_log.h"
#include "hal.h"
#include "hal_esp32c3_poc.h"

/*
 * First real-hardware run of the portable engine/protocol code, on the
 * ESP32-C3 board available while waiting for the project's real ESP32-S3
 * target (see firmware/README.md and firmware/hal/esp32c3_poc/). Zero
 * changes to engine/ or protocol/ -- only hal_esp32c3_poc.c is new.
 *
 * Measures how accurately a 5ms DELAY is actually honored end to end
 * (esp_rom_delay_us busy-wait + scheduler dispatch overhead), over many
 * runs. This is real measured data, not a promise -- but it is measured
 * on the WRONG chip for this project's final numbers; Phase 7 must
 * re-measure on the real ESP32-S3 with real GPTimer/RMT. Result recorded
 * in docs/09-strategie-test-timing.md §9.4 (2026-09-17 run: mean 5004.08us,
 * stddev 0.83us for a requested 5000us delay).
 */

#define N_RUNS 200
#define REQUESTED_DELAY_US 5000

static const char *TEST_JSON =
    "{\"version\":1,\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
    "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"ms\"}},"
    "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"off\"}}"
    "],\"connections\":["
    "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
    "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
    "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
    "]}";

static tf_device_t dev;

/* "Arm and forget" pattern (docs/06-moteur-de-blocs.md §6.2), using
 * scheduler_next_wakeup() instead of a fixed-period poll: wait exactly
 * until the next deadline, then deliver the tick. A real GPTimer-backed
 * hal/esp32s3 would arm a one-shot hardware alarm here instead of
 * busy-waiting; this PoC busy-waits because it has no ISR plumbing, but
 * the wait duration itself is still real, hardware-timed (esp_rom_delay_us). */
static void run_to_completion(void) {
    while (scheduler_active_context_count(&dev.scheduler) > 0) {
        uint32_t wakeup;
        if (!scheduler_next_wakeup(&dev.scheduler, &wakeup)) {
            break;
        }
        uint32_t now = hal_now_ticks();
        int64_t remaining = (int64_t)wakeup - (int64_t)now;
        if (remaining > 0) {
            esp_rom_delay_us((uint32_t)remaining);
        }
        scheduler_on_timer_tick(&dev.scheduler, hal_now_ticks());
    }
}

void app_main(void) {
    hal_esp32c3_poc_init();
    tf_device_init(&dev);

    char upload_cmd[512];
    snprintf(upload_cmd, sizeof(upload_cmd), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", TEST_JSON);
    char resp[512];
    tf_dispatch_command(&dev, upload_cmd, strlen(upload_cmd), resp, sizeof(resp));
    printf("upload: %s\n", resp);

    static double deltas[N_RUNS];
    const char *start_cmd = "{\"cmd\":\"START\"}";

    for (int i = 0; i < N_RUNS; i++) {
        tf_dispatch_command(&dev, start_cmd, strlen(start_cmd), resp, sizeof(resp));
        run_to_completion();

        tf_log_event_t events[8];
        size_t n = tf_log_drain(events, 8);
        uint32_t on_tick = 0, off_tick = 0;
        for (size_t k = 0; k < n; k++) {
            if (events[k].kind == TF_LOG_OUTPUT_WRITE && events[k].channel == 0) {
                if (events[k].value) on_tick = events[k].tick;
                else off_tick = events[k].tick;
            }
        }
        deltas[i] = (double)(off_tick - on_tick);
    }

    double sum = 0, min = deltas[0], max = deltas[0];
    for (int i = 0; i < N_RUNS; i++) {
        sum += deltas[i];
        if (deltas[i] < min) min = deltas[i];
        if (deltas[i] > max) max = deltas[i];
    }
    double mean = sum / N_RUNS;
    double sq = 0;
    for (int i = 0; i < N_RUNS; i++) {
        double d = deltas[i] - mean;
        sq += d * d;
    }
    double stddev = sqrt(sq / N_RUNS);

    printf("\n=== TriggerFlow engine on real hardware: DELAY 5000us over %d runs ===\n", N_RUNS);
    printf("board: ESP32-C3 dev board (project's real target is ESP32-S3)\n");
    printf("clock: hal_now_ticks() = esp_timer_get_time() (hardware-timer-backed, per docs/07 sec7.7)\n");
    printf("requested: %d us\n", REQUESTED_DELAY_US);
    printf("min=%.1f us max=%.1f us mean=%.2f us stddev=%.2f us\n", min, max, mean, stddev);
    printf("mean error vs requested: %.2f us\n", mean - REQUESTED_DELAY_US);
}
