#include "fw_update.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"
#include "driver/temperature_sensor.h"
#include "tf_commands.h"
#include "hal.h"
#include "hal_esp32s3.h"
#include "board_v3.h"
#include "usb_transport.h"
#include "http_server.h"
#include "tf_status_led.h"

/*
 * Real integration of the ESP32-S3 HAL: a dedicated engine task on Core 1
 * owns the scheduler, and the USB CDC transport runs comms on Core 0 --
 * the split docs/08-synchronisation.md §8.1 describes.
 *
 * The ISRs (GPTimer alarm, GPIO edge) do NOT run the engine. They post a
 * small event onto a static queue and return; engine_task drains it.
 *
 * That was rewritten 2026-09-18 after a hard, reproducible board hang.
 * Before it, on_gptimer_alarm() called scheduler_on_timer_tick() ->
 * scheduler_advance() -> exec() -> hal_pulse_output() -> rmt_transmit()
 * directly from the GPTimer ISR. A single pulse survived that; two
 * chained pulses on the same channel, reached after a fan-out and a 2s
 * delay, wedged the board completely -- no command answered again until
 * a physical RESET. The RMT driver's transmit path simply isn't ISR-safe
 * when the channel is still busy. The same arrangement also left the
 * Scheduler/Graph mutated by the TinyUSB task (Core 0) while an ISR
 * advanced it, with no lock anywhere, and made every lazy
 * ensure_*_configured() allocate from interrupt context -- which
 * docs/08 §8.6 forbids outright.
 *
 * Note what could and could not catch this: hal_esp32s3.c compiles
 * cleanly, and every one of the 242 mock-HAL host tests passes, because
 * the mock's hal_pulse_output() just appends to an array and the host
 * tests have no interrupt context at all. Same family as the GPTimer
 * state-machine crash of 2026-09-17 -- a real runtime contract, invisible
 * to compile-time and mock-level verification.
 *
 * The hardcoded UPLOAD_PROGRAM/START below stay purely so the board does
 * something demonstrable with no host connected; the real path is the
 * editor driving `dev` over USB.
 *
 * TEST_JSON's PHOTOGATE branch exists specifically to give
 * hal_esp32s3_register_input_callback() an input channel to register.
 */

/* Second, parallel branch (node 5/6) exists purely to give the compiled
 * graph one input channel, so hal_esp32s3_register_input_callback()
 * below has something real to register -- otherwise the loop over
 * dev.graph.channel_is_input would iterate zero times and the new
 * function would never actually get exercised, even at compile time. */
#if !CONFIG_TF_BOARD_TRIGGERFLOW_V3
static const char *TEST_JSON =
    "{\"version\":1,\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
    "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"ms\"}},"
    "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"off\"}},"
    "{\"id\":5,\"type\":\"INPUT\",\"params\":{\"channel\":\"PHOTOGATE 1\",\"edge\":\"falling\"}},"
    "{\"id\":6,\"type\":\"END\",\"params\":{}}"
    "],\"connections\":["
    "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
    "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
    "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
    "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
    "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"in\"}}"
    "]}";
#endif

static tf_device_t dev;

/* ---- engine task plumbing (2026-09-18) ---- */

#define ENGINE_EV_TIMER 0
#define ENGINE_EV_INPUT 1

typedef struct {
    uint8_t kind;
    uint16_t channel; /* ENGINE_EV_INPUT only */
    uint32_t tick;    /* ENGINE_EV_INPUT only: edge time, read in the ISR (2026-11-01) */
} engine_event_t;

#define ENGINE_QUEUE_LEN 16

/* Everything below is statically allocated on purpose: docs/08 §8.6
 * forbids any dynamic allocation between an interrupt firing and the
 * next alarm being armed, and an ISR that posts to this queue sits
 * squarely on that path. */
static StaticQueue_t s_engine_queue_struct;
static uint8_t s_engine_queue_storage[ENGINE_QUEUE_LEN * sizeof(engine_event_t)];
static QueueHandle_t s_engine_queue;

/* Input edges the GPIO ISR could not queue because the engine queue was full
 * (2026-12-04). Written only from that ISR (Core 1, level 3), read as a plain word by GET_STATUS: a lost count by one at
 * worst, never a torn value. DRAM, not IRAM-const: the ISRs write it. */
static volatile uint32_t DRAM_ATTR s_lost_queue_full;

static uint32_t lost_queue_full_count(void) {
    return s_lost_queue_full;
}

static StaticSemaphore_t s_engine_mutex_struct;
static SemaphoreHandle_t s_engine_mutex; /* priority-inheriting: the engine task must not be held off by the lower-priority USB task */

/* 8 KB (was 4 KB, 2026-11-12): scheduler_advance() recurses once per
 * fan-out branch, and the drivers called from exec() (RMT, I2C) and their
 * log lines run on this stack too. Not measured on the board. */
static StackType_t s_engine_stack[8192];
static StaticTask_t s_engine_task_struct;

static void engine_lock(void *ctx) {
    (void)ctx;
    xSemaphoreTake(s_engine_mutex, portMAX_DELAY);
}

static void engine_unlock(void *ctx) {
    (void)ctx;
    xSemaphoreGive(s_engine_mutex);
}

/* Command lock (2026-12-02): one command at a time, whoever sends it (USB,
 * web page, board task). The engine task never takes it; tf_dispatch_command()
 * takes the engine lock itself, only as long as each command needs it (see
 * tf_device_t.engine_lock). Before this, the transports held the engine lock
 * for the whole command, and the engine waited for the web server up to
 * 938 us after an input edge while the page was being reloaded. */
static StaticSemaphore_t s_cmd_mutex_struct;
static SemaphoreHandle_t s_cmd_mutex;

static void cmd_lock(void *ctx) {
    (void)ctx;
    xSemaphoreTake(s_cmd_mutex, portMAX_DELAY);
}

static void cmd_unlock(void *ctx) {
    (void)ctx;
    xSemaphoreGive(s_cmd_mutex);
}

/* Whether a sequence is running, for the status LED (2026-12-02). Written
 * under the engine lock by the engine task and after_command(), read with no
 * lock by the LED task. Before this, the LED task (priority 1, Core 0) took
 * the engine lock every 20 ms to count the contexts itself; preempted by the
 * Wi-Fi while holding it, it made the engine wait 777 us after an input edge
 * (measured on the V3 board, 1 reaction in 10 000). */
static volatile bool s_sequence_running;

static bool on_gptimer_alarm(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx);

/* Arms the GPTimer for whatever CTX_WAITING_TIMER context is due next.
 * Returns true if that deadline is ALREADY in the past, in which case
 * the caller must advance the scheduler again immediately instead of
 * waiting: a GPTimer alarm set behind the running counter doesn't fire
 * until the counter wraps (~71 minutes at 1MHz), which would look
 * exactly like a hung sequence. That window is real now that the engine
 * runs in a task -- the scheduler is advanced some microseconds after
 * the deadline rather than inside the interrupt itself.
 *
 * Caller must hold s_engine_mutex (it reads scheduler state). If nothing
 * is waiting -- sequence finished, or nothing started yet -- this is a
 * no-op, leaving no stale alarm armed for a program that moved on. */
static bool rearm_next_alarm_locked(void) {
    uint32_t next_tick;
    /* En pause, scheduler_on_timer_tick() ne fait rien : une échéance déjà
     * passée resterait « à traiter » pour toujours et engine_task tournerait
     * en boucle, watchdog compris (bug trouvé 2026-11-13). Pas d'alarme en
     * pause ; RESUME réarme (after_dispatch). */
    if (dev.scheduler.paused) {
        return false;
    }
    if (!scheduler_next_wakeup(&dev.scheduler, &next_tick)) {
        return false;
    }
    hal_esp32s3_arm_alarm(next_tick, on_gptimer_alarm, NULL);
    /* Signed difference so this stays correct across counter wrap. */
    return (int32_t)(next_tick - hal_now_ticks()) <= 0;
}

static void on_gpio_input(uint16_t channel, uint32_t tick, void *user_ctx);

/* Which channels currently have a GPIO interrupt attached, and on which
 * edge. Compared against the loaded graph after every command so the
 * pins follow the program actually running -- see sync_input_pins_locked(). */
static bool s_input_armed[TF_MAX_CHANNELS];
static bool s_input_armed_falling[TF_MAX_CHANNELS];

/* Points every channel index of the loaded program at its physical pin
 * (2026-11-01). Must run before sync_input_pins_locked(): on the V3 board
 * a channel's pin follows its NAME, so a new program can move index 0
 * from one pin to another, and the input state tracked below is per
 * index. The HAL detaches the old pin's interrupt itself when that
 * happens; this only forgets that one was armed. Cheap enough for the
 * once-a-second GET_STATUS poll: one name lookup per channel. */
static void sync_channel_bindings_locked(void) {
    for (uint16_t ch = 0; ch < TF_MAX_CHANNELS; ch++) {
        const char *name = (ch < dev.graph.channel_count) ? dev.graph.channel_names[ch] : NULL;
        if (hal_esp32s3_bind_channel(ch, name)) {
            s_input_armed[ch] = false;
        }
    }
}

/* Creates the RMT channel of every pulse channel of the loaded program
 * (2026-12-02). Must run after sync_channel_bindings_locked(): before it, a
 * channel index still points at the previous program's pin, or at no pin
 * after a boot -- which is why the call tf_commands.c makes at
 * UPLOAD_PROGRAM prepared nothing on the V3 board. Runs here, in the
 * TinyUSB task on Core 0, never in the engine task: hal_pulse_output() no
 * longer creates channels (see its comment in hal_esp32s3.c). Cheap when
 * nothing changed: the HAL finds the existing slot and returns. Caller
 * holds s_engine_mutex (it reads the graph). */
static void sync_pulse_channels_locked(void) {
    for (uint16_t ch = 0; ch < dev.graph.channel_count; ch++) {
        if (dev.graph.channel_is_pulse[ch]) {
            hal_pulse_prepare(ch);
        }
    }
}

#if CONFIG_TF_BOARD_TRIGGERFLOW_V3
/* What was last handed to tf_v3_set_input_override() per sensor input,
 * so the once-a-second GET_STATUS poll doesn't touch the chips (or wait
 * on board_v3.c's lock) when nothing changed. */
static bool s_override_known[TF_V3_INPUTS];
static bool s_override_manual[TF_V3_INPUTS];
static tf_input_config_t s_override_cfg[TF_V3_INPUTS];

/* Passes the loaded program's manual input settings (INPUT blocks with
 * "tuning":"manual", Graph.channel_input_*) to the board; every input the
 * program doesn't set by hand goes back to automatic. Runs after
 * sync_channel_bindings_locked(), which decides which input a channel is.
 * Caller holds s_engine_mutex. */
static void sync_input_settings_locked(void) {
    bool manual[TF_V3_INPUTS] = { false };
    tf_input_config_t cfg[TF_V3_INPUTS];
    memset(cfg, 0, sizeof(cfg));
    for (uint16_t ch = 0; ch < dev.graph.channel_count; ch++) {
        int idx = hal_esp32s3_channel_input_index(ch);
        if (idx < 0 || !dev.graph.channel_input_manual[ch]) continue;
        manual[idx] = true;
        cfg[idx].gain = dev.graph.channel_input_gain[ch];
        cfg[idx].threshold_mv = dev.graph.channel_input_threshold_mv[ch];
        cfg[idx].pullup = dev.graph.channel_input_pullup[ch];
    }
    for (int i = 0; i < TF_V3_INPUTS; i++) {
        bool same = s_override_known[i] && s_override_manual[i] == manual[i] &&
                    (!manual[i] || memcmp(&s_override_cfg[i], &cfg[i], sizeof(cfg[i])) == 0);
        if (same) continue;
        tf_v3_set_input_override(i, manual[i] ? &cfg[i] : NULL);
        s_override_known[i] = true;
        s_override_manual[i] = manual[i];
        s_override_cfg[i] = cfg[i];
    }
}
#endif

/* Makes the real GPIO interrupts match the currently loaded program.
 *
 * Added 2026-09-18, fixing a gap of exactly the same shape as the
 * "USB-driven START never armed the GPTimer" bug of 2026-09-17: the
 * registration loop existed only in app_main(), for its own hardcoded
 * boot demo. A program uploaded over USB -- i.e. every real program --
 * never got its input pins wired to an ISR at all, so PHOTOGATE,
 * DIGITAL_INPUT, INPUT_EDGE, TRIGGER and PIEZO could never fire. The
 * boot demo hid it, because at boot the loop did run.
 *
 * Only acts on differences, since this is called after every command
 * including the editor's once-a-second GET_STATUS poll -- re-running
 * gpio_config() on a live pin at 1Hz would be pointless churn.
 *
 * Caller must hold s_engine_mutex (it reads the graph). */
static void sync_input_pins_locked(void) {
    for (uint16_t ch = 0; ch < TF_MAX_CHANNELS; ch++) {
        bool want = (ch < dev.graph.channel_count) && dev.graph.channel_is_input[ch];
        bool falling = want && dev.graph.channel_edge_falling[ch];
        if (want) {
            if (!s_input_armed[ch] || s_input_armed_falling[ch] != falling) {
                hal_esp32s3_register_input_callback(ch, falling, on_gpio_input, NULL);
                s_input_armed[ch] = true;
                s_input_armed_falling[ch] = falling;
            }
        } else if (s_input_armed[ch]) {
            /* The new program doesn't read this channel -- hand it back,
             * otherwise it stays stuck in input mode and a program
             * reusing it as an output would drive nothing. */
            hal_esp32s3_release_input(ch);
            s_input_armed[ch] = false;
        }
    }
}

/* The hook usb_transport.c calls after each dispatched command, from the
 * TinyUSB task. Takes the lock itself -- the transport released it
 * before getting here. */
static void after_command(void *ctx) {
    (void)ctx;
    /* Read-only commands (GET_STATUS every second, GET_LOG, ...) change
     * nothing to follow: skip the engine lock, so the engine task never
     * waits for them (2026-11-04, see tf_device_t.needs_sync). Set under
     * the lock by tf_dispatch_command(), cleared here under the lock. */
    if (!dev.needs_sync) return;
    engine_lock(NULL);
    dev.needs_sync = false;
    sync_channel_bindings_locked();
    sync_pulse_channels_locked();
#if CONFIG_TF_BOARD_TRIGGERFLOW_V3
    sync_input_settings_locked();
#endif
    sync_input_pins_locked();
    while (rearm_next_alarm_locked()) {
        scheduler_catch_up(&dev.scheduler, hal_now_ticks());
    }
    s_sequence_running = scheduler_active_context_count(&dev.scheduler) > 0;
    engine_unlock(NULL);
}

/* Both ISRs do nothing but hand the event over. No scheduler call, no
 * HAL call, no allocation -- see this file's header comment for what
 * happened when they did. A full queue means the engine task is
 * genuinely behind, and dropping the event is better than blocking in
 * an interrupt; the timer case self-corrects because the engine task
 * re-reads hal_now_ticks() and catches up every waiting context at once. */
static bool IRAM_ATTR on_gptimer_alarm(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx) {
    (void)timer;
    (void)edata;
    (void)user_ctx;
    BaseType_t higher_woken = pdFALSE;
    engine_event_t ev = { .kind = ENGINE_EV_TIMER, .channel = 0, .tick = 0 };
    /* Not counted when the queue is full (2026-12-30): the events already in it
     * make the engine task catch up, so nothing is lost. Counting it showed
     * thousands of lost input edges after a LOOP stopped by TF_BURST_MAX_STEPS. */
    (void)xQueueSendFromISR(s_engine_queue, &ev, &higher_woken);
    return higher_woken == pdTRUE; /* let the driver yield straight to the engine task */
}

static void IRAM_ATTR on_gpio_input(uint16_t channel, uint32_t tick, void *user_ctx) {
    (void)user_ctx;
    BaseType_t higher_woken = pdFALSE;
    /* `tick` was read first thing in the HAL's ISR: everything after it
     * (firing the armed outputs, queueing, the context switch, the engine
     * task waiting for its lock) is latency the program must not see --
     * scheduler_on_input_event_at() times what follows the input from it. */
    engine_event_t ev = { .kind = ENGINE_EV_INPUT, .channel = channel, .tick = tick };
    if (xQueueSendFromISR(s_engine_queue, &ev, &higher_woken) != pdTRUE) {
        s_lost_queue_full++;
    }
    if (higher_woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

/* Sole owner of the Scheduler's execution path, pinned to Core 1. Fine
 * timing still belongs to the peripherals (GPTimer/RMT/MCPWM) -- this
 * task only decides what happens next, so the cost of leaving the ISR is
 * one context switch on a core that has nothing else to do. */
static void engine_task(void *arg) {
    (void)arg;
    for (;;) {
        engine_event_t ev;
        if (xQueueReceive(s_engine_queue, &ev, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        engine_lock(NULL);
        if (ev.kind == ENGINE_EV_INPUT) {
            scheduler_on_input_event_at(&dev.scheduler, ev.channel, ev.tick);
        } else {
            scheduler_on_timer_tick(&dev.scheduler, hal_now_ticks());
        }
        while (rearm_next_alarm_locked()) {
            scheduler_catch_up(&dev.scheduler, hal_now_ticks());
        }
        s_sequence_running = scheduler_active_context_count(&dev.scheduler) > 0;
        engine_unlock(NULL);
    }
}

#if CONFIG_TF_BOARD_TRIGGERFLOW_V3
/* V3 board chips (board_v3.c): follows the +5V, re-reads the sensor
 * identification lines and re-applies each input's settings, once a
 * second. Core 0, low priority: nothing here is timing-critical, and the
 * engine task on Core 1 must never wait behind it except for the short
 * MCP23017 writes of the relay and servo supply. */
static StackType_t s_board_stack[3072];
static StaticTask_t s_board_task_struct;

/* The +5V went away: the valves, flashes and servo have lost their
 * supply and the sensor front ends are dead, so a running sequence can no
 * longer do what it shows. Stopped through the ordinary STOP command, so
 * every output goes to its safe state exactly as for a user STOP, then
 * marked ERROR so the editor shows that it did not end normally. A new
 * START is still accepted once the supply is back. */
static void stop_on_power_loss(void) {
    cmd_lock(NULL);
    engine_lock(NULL);
    bool active = dev.state == TF_ENGINE_RUNNING || dev.state == TF_ENGINE_PAUSED;
    engine_unlock(NULL);
    if (active) {
        static const char stop_cmd[] = "{\"cmd\":\"STOP\"}";
        char resp[64];
        tf_dispatch_command(&dev, stop_cmd, sizeof(stop_cmd) - 1, resp, sizeof(resp));
        engine_lock(NULL);
        dev.state = TF_ENGINE_ERROR;
        engine_unlock(NULL);
    }
    cmd_unlock(NULL);
    if (active) {
        printf("+5V lost: program stopped\n");
        after_command(NULL);
    }
}

static void board_task(void *arg) {
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (tf_v3_poll()) {
            stop_on_power_loss();
        }
    }
}

/* Status LED on the V3 board (LED1, MCP23017 U111 GPB1 = spare bit
 * TF_V3_EXP_SPARE, active high, decided 2026-12-01). Pattern logic lives in
 * engine/src/tf_status_led.c; this task only feeds it the state and writes
 * the level. Core 0, low priority, every 20 ms. Written through the expander
 * only when the level changes (tf_v3_expander_write checks that itself).
 * Error code: the last refused UPLOAD_PROGRAM (dev.upload_error). Engine
 * ERROR state is not signalled yet. */
static StackType_t s_led_stack[2048];
static StaticTask_t s_led_task_struct;

static void status_led_task(void *arg) {
    (void)arg;
    tf_status_led_t led;
    tf_status_led_init(&led, pdTICKS_TO_MS(xTaskGetTickCount()));
    for (;;) {
        tf_status_led_inputs_t in = { false, false, 0 };
        /* No engine lock (2026-12-02, see s_sequence_running). upload_error
         * is one byte, written by UPLOAD_PROGRAM: a read never sees half of it. */
        in.sequence_running = s_sequence_running;
        in.error_blinks = dev.upload_error;
        in.usb_connected = usb_transport_connected();
        tf_v3_expander_write(TF_V3_EXP_SPARE,
                             tf_status_led_level(&led, pdTICKS_TO_MS(xTaskGetTickCount()), &in));
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
#endif

/* Shooting mode (2026-12-03). Core 0, low priority, every 50 ms; nothing
 * here is timing-critical and the engine never waits for it.
 *
 * A program uploaded with START "shoot_mode":"on" has the board's Wi-Fi
 * switched off while it runs (running or paused), and back on once it ends or
 * is stopped. The Wi-Fi goes off only after the sequence has run for
 * SHOOT_WIFI_GRACE_MS, so the answer to a START sent from the phone page still
 * reaches the phone, and only once the smart plug requests issued so far are
 * sent (a light switched off at the start), waiting at most SHOOT_PLUG_WAIT_MS
 * more. Plug requests issued while it is off are held by the HAL and sent when
 * it is back.
 *
 * The board's buttons are inside the enclosure, so the phone is the only way
 * to stop a program that never ends: the Wi-Fi comes back after
 * Graph.shoot_max_min minutes even if the program still runs, and stays on
 * until that sequence ends (0 = no limit). Whether the shooting mode removes
 * the rare late reactions seen with the Wi-Fi on is not measured yet. */
#define SHOOT_POLL_MS 50
#define SHOOT_WIFI_GRACE_MS 500
#define SHOOT_PLUG_WAIT_MS 2500
static StackType_t s_shoot_stack[4096];
static StaticTask_t s_shoot_task_struct;

/* On-chip temperature probe (2026-12-03), read once a second from the shoot
 * task (core 0, low priority, never under the engine lock) and cached for
 * GET_STATUS. It is the silicon's temperature, not the enclosure's or the air's. */
#define CHIP_TEMP_EVERY_POLLS (1000 / SHOOT_POLL_MS)
static temperature_sensor_handle_t s_temp_sensor = NULL;
static volatile float s_chip_temp_c = 0.0f;
static volatile bool s_chip_temp_valid = false;

static bool chip_temp_cached(float *out) {
    if (!s_chip_temp_valid) return false;
    *out = s_chip_temp_c;
    return true;
}

static void chip_temp_init(void) {
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100);
    if (temperature_sensor_install(&cfg, &s_temp_sensor) != ESP_OK ||
        temperature_sensor_enable(s_temp_sensor) != ESP_OK) {
        printf("chip temperature probe unavailable\n");
        s_temp_sensor = NULL;
    }
}

static void chip_temp_poll(void) {
    float celsius = 0.0f;
    if (s_temp_sensor != NULL && temperature_sensor_get_celsius(s_temp_sensor, &celsius) == ESP_OK) {
        s_chip_temp_c = celsius;
        s_chip_temp_valid = true;
    }
}

static void shoot_task(void *arg) {
    (void)arg;
    bool in_sequence = false;
    bool wifi_cut = false;
    bool limit_reached = false;
    TickType_t started = 0;
    unsigned polls = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(SHOOT_POLL_MS));
        if (++polls >= CHIP_TEMP_EVERY_POLLS) {
            polls = 0;
            chip_temp_poll();
        }

        /* No lock: one bool or one 16-bit word each, and the graph only
         * changes on an UPLOAD_PROGRAM, which is refused while a sequence runs. */
        bool shoot = dev.program_loaded && dev.graph.shoot_mode && s_sequence_running;
        if (!shoot) {
            in_sequence = false;
            wifi_cut = false;
            limit_reached = false;
        } else {
            TickType_t now = xTaskGetTickCount();
            if (!in_sequence) {
                in_sequence = true;
                started = now;
            }
            uint32_t elapsed_ms = (uint32_t)pdTICKS_TO_MS(now - started);
            uint32_t max_min = dev.graph.shoot_max_min;
            if (max_min != 0 && elapsed_ms >= max_min * 60000u) {
                if (!limit_reached) printf("shooting mode: %u min reached, Wi-Fi back on\n", (unsigned)max_min);
                limit_reached = true;
                wifi_cut = false;
            } else if (!wifi_cut && !limit_reached && elapsed_ms >= SHOOT_WIFI_GRACE_MS &&
                       (hal_plug_idle() || elapsed_ms >= SHOOT_WIFI_GRACE_MS + SHOOT_PLUG_WAIT_MS)) {
                /* Once off, it stays off until the sequence ends or the limit:
                 * plug requests held meanwhile must not bring it back. */
                wifi_cut = true;
            }
        }
        hal_wifi_set_off(wifi_cut);
    }
}

void app_main(void) {
    hal_esp32s3_init();
    hal_plug_init();
    tf_device_init(&dev);
    chip_temp_init();
    dev.chip_temp_c = chip_temp_cached;
    dev.lost_queue_full = lost_queue_full_count;
    /* E5 (2026-12-04): outputs behind a join of timer waits armed for the
     * interrupt. Build with -DTF_FOLD_JOINS=0 to get the engine path back. */
#ifndef TF_FOLD_JOINS
#define TF_FOLD_JOINS 1
#endif
    scheduler_set_fold_joins(TF_FOLD_JOINS != 0);
    fw_update_init(&dev);
#if CONFIG_TF_BOARD_TRIGGERFLOW_V3
    tf_v3_init();
    dev.sensors_json = tf_v3_sensors_json;
    dev.input_test = &tf_v3_input_test_ops;
    xTaskCreateStaticPinnedToCore(board_task, "tf_board", sizeof(s_board_stack) / sizeof(StackType_t),
                                  NULL, 2, s_board_stack, &s_board_task_struct, 0);
    xTaskCreateStaticPinnedToCore(status_led_task, "tf_led", sizeof(s_led_stack) / sizeof(StackType_t),
                                  NULL, 1, s_led_stack, &s_led_task_struct, 0);
#endif

    s_engine_queue = xQueueCreateStatic(ENGINE_QUEUE_LEN, sizeof(engine_event_t),
                                        s_engine_queue_storage, &s_engine_queue_struct);
    s_engine_mutex = xSemaphoreCreateMutexStatic(&s_engine_mutex_struct);
    s_cmd_mutex = xSemaphoreCreateMutexStatic(&s_cmd_mutex_struct);
    dev.engine_lock = engine_lock;
    dev.engine_unlock = engine_unlock;
    dev.engine_lock_ctx = NULL;
    /* Highest priority there is (2026-12-02, was configMAX_PRIORITIES - 2),
     * on Core 1, which is reserved for the engine -- a timer deadline or an
     * input must not queue behind anything. At MAX - 2 the engine tied with
     * the Wi-Fi task: a network task holding a lock the Wi-Fi task waited for
     * inherited that priority, ran on Core 1 (tcpip and httpd have no core
     * affinity), and the engine could not preempt it -- 50 us to 3.7 ms late
     * after an input edge, a few times in 10 000 (measured on the V3 board,
     * web page reloaded without pause). Shared with ESP-IDF's IPC task, which
     * runs as briefly as the engine does. */
    xTaskCreateStaticPinnedToCore(engine_task, "tf_engine", sizeof(s_engine_stack) / sizeof(StackType_t),
                                  NULL, configMAX_PRIORITIES - 1, s_engine_stack, &s_engine_task_struct, 1);

    static const usb_transport_hooks_t hooks = {
        .lock = cmd_lock,
        .unlock = cmd_unlock,
        .after_dispatch = after_command,
        .ctx = NULL,
    };
    usb_transport_init(&dev, &hooks);
    /* Page web de pilotage sur le Wi-Fi de la carte (2026-11-13), même verrou des commandes. */
    http_server_start(&dev, &hooks);
    xTaskCreateStaticPinnedToCore(shoot_task, "tf_shoot", sizeof(s_shoot_stack) / sizeof(StackType_t),
                                  NULL, 2, s_shoot_stack, &s_shoot_task_struct, 0);

#if CONFIG_TF_BOARD_TRIGGERFLOW_V3
    /* No boot demo on the real board (2026-11-01): it would drive a real
     * valve at every power-up. Pins are still bound and parked at rest. */
    after_command(NULL);
#else
    /* The boot demo sends commands like the USB task does, so it takes the
     * same command lock. */
    char upload_cmd[768]; /* TEST_JSON grew past 512 bytes once the PHOTOGATE branch was added */
    snprintf(upload_cmd, sizeof(upload_cmd), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", TEST_JSON);
    char resp[512];
    cmd_lock(NULL);
    tf_dispatch_command(&dev, upload_cmd, strlen(upload_cmd), resp, sizeof(resp));
    cmd_unlock(NULL);
    printf("upload: %s\n", resp);

    /* Arms a GPIO ISR for every input channel the compiled program
     * actually uses, in the edge direction it asked for -- the real
     * integration point for scheduler_on_input_event(). Same call the
     * USB path makes after every command, so the boot demo and an
     * uploaded program go through identical code. */
    engine_lock(NULL);
    sync_channel_bindings_locked();
    sync_input_pins_locked();
    engine_unlock(NULL);

    const char *start_cmd = "{\"cmd\":\"START\"}";
    cmd_lock(NULL);
    tf_dispatch_command(&dev, start_cmd, strlen(start_cmd), resp, sizeof(resp));
    cmd_unlock(NULL);
    after_command(NULL);
#endif

    /* The real work happens in engine_task() on Core 1 and in
     * usb_transport.c's RX callback (comms, its own TinyUSB task on Core
     * 0) -- this task just stays alive. */
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
