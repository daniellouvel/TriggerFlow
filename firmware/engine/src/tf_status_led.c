#include "tf_status_led.h"

/* Pattern timings, in milliseconds. */
#define BOOT_WINDOW_MS    1500u
#define BOOT_PERIOD_MS     250u
#define BOOT_ON_MS         100u

#define ERR_BLINK_ON_MS    150u
#define ERR_BLINK_PERIOD_MS 300u
#define ERR_PAUSE_MS      1200u

#define USB_PERIOD_MS     400u
#define USB_ON_MS         200u

#define HEART_PERIOD_MS  2000u
#define HEART_ON_MS       100u

void tf_status_led_init(tf_status_led_t *led, uint32_t now_ms) {
    led->boot_ms = now_ms;
}

bool tf_status_led_level(const tf_status_led_t *led, uint32_t now_ms,
                         const tf_status_led_inputs_t *in) {
    /* Unsigned subtraction stays correct across the 32-bit wrap. */
    uint32_t elapsed = now_ms - led->boot_ms;

    /* 1. Never light during a sequence. */
    if (in->sequence_running) {
        return false;
    }

    /* 2. Boot: a short flash pattern for the first moments. */
    if (elapsed < BOOT_WINDOW_MS) {
        return (elapsed % BOOT_PERIOD_MS) < BOOT_ON_MS;
    }

    /* 3. Fault: N blinks, then a pause, repeated. */
    if (in->error_blinks > 0) {
        uint32_t burst = (uint32_t)in->error_blinks * ERR_BLINK_PERIOD_MS;
        uint32_t cycle = burst + ERR_PAUSE_MS;
        /* Count from the end of the boot window, so the first burst starts there. */
        uint32_t phase = (elapsed - BOOT_WINDOW_MS) % cycle;
        if (phase >= burst) {
            return false;               /* pause between bursts */
        }
        return (phase % ERR_BLINK_PERIOD_MS) < ERR_BLINK_ON_MS;
    }

    /* 4. USB serial connected: fast blink. */
    if (in->usb_connected) {
        return (elapsed % USB_PERIOD_MS) < USB_ON_MS;
    }

    /* 5. Idle heartbeat. */
    return (elapsed % HEART_PERIOD_MS) < HEART_ON_MS;
}
