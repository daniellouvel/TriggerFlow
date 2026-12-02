#include "tf_status_led.h"
#include "tf_commands.h"
#include "test_util.h"
#include <string.h>

/*
 * Status LED patterns (2026-12-01). Pure logic: no HAL, no scheduler.
 * Checked at known instants relative to boot.
 */

static tf_status_led_inputs_t idle(void) {
    tf_status_led_inputs_t in = { false, false, 0 };
    return in;
}

void test_status_led(TestResult *r) {
    tf_status_led_t led;

    /* --- Priority 1: never lit during a sequence, whatever else is true --- */
    tf_status_led_init(&led, 0);
    {
        tf_status_led_inputs_t in = idle();
        in.sequence_running = true;
        in.usb_connected = true;
        in.error_blinks = 3;
        for (uint32_t t = 2000; t < 10000; t += 37) {
            TF_CHECK(r, tf_status_led_level(&led, t, &in) == false);
        }
    }

    /* --- Priority 2: boot window flashes, then settles --- */
    tf_status_led_init(&led, 1000);
    {
        tf_status_led_inputs_t in = idle();
        TF_CHECK(r, tf_status_led_level(&led, 1000, &in) == true);   /* elapsed 0: on */
        TF_CHECK(r, tf_status_led_level(&led, 1099, &in) == true);   /* still in 100 ms on-slice */
        TF_CHECK(r, tf_status_led_level(&led, 1100, &in) == false);  /* off slice */
        TF_CHECK(r, tf_status_led_level(&led, 1250, &in) == true);   /* next flash */
    }

    /* --- Priority 3: error code N gives N blinks then a pause --- */
    tf_status_led_init(&led, 0);
    {
        tf_status_led_inputs_t in = idle();
        in.error_blinks = 2;
        /* After the boot window (1500 ms). Cycle = 2*300 + 1200 = 1800 ms.
         * Burst starts at 1500 (phase 0). */
        TF_CHECK(r, tf_status_led_level(&led, 1500, &in) == true);   /* blink 1 on */
        TF_CHECK(r, tf_status_led_level(&led, 1650, &in) == false);  /* blink 1 off slice */
        TF_CHECK(r, tf_status_led_level(&led, 1800, &in) == true);   /* blink 2 on */
        TF_CHECK(r, tf_status_led_level(&led, 1950, &in) == false);  /* blink 2 off slice */
        TF_CHECK(r, tf_status_led_level(&led, 2200, &in) == false);  /* pause */
        TF_CHECK(r, tf_status_led_level(&led, 2900, &in) == false);  /* pause end */
        TF_CHECK(r, tf_status_led_level(&led, 3300, &in) == true);   /* next cycle starts */
    }

    /* --- Priority 4: USB connected -> fast blink (400 ms period, 200 on) --- */
    tf_status_led_init(&led, 0);
    {
        tf_status_led_inputs_t in = idle();
        in.usb_connected = true;
        TF_CHECK(r, tf_status_led_level(&led, 2000, &in) == true);
        TF_CHECK(r, tf_status_led_level(&led, 2199, &in) == true);
        TF_CHECK(r, tf_status_led_level(&led, 2200, &in) == false);
        TF_CHECK(r, tf_status_led_level(&led, 2400, &in) == true);
    }

    /* --- Priority 5: idle heartbeat (2000 ms period, 100 on) --- */
    tf_status_led_init(&led, 0);
    {
        tf_status_led_inputs_t in = idle();
        TF_CHECK(r, tf_status_led_level(&led, 4000, &in) == true);
        TF_CHECK(r, tf_status_led_level(&led, 4099, &in) == true);
        TF_CHECK(r, tf_status_led_level(&led, 4100, &in) == false);
        TF_CHECK(r, tf_status_led_level(&led, 6000, &in) == true);
    }

    /* --- Error beats USB, but not a running sequence --- */
    tf_status_led_init(&led, 0);
    {
        tf_status_led_inputs_t in = idle();
        in.usb_connected = true;
        in.error_blinks = 1;
        /* 1 blink: cycle 1500 ms, on during [1500,1650) */
        TF_CHECK(r, tf_status_led_level(&led, 1500, &in) == true);
        TF_CHECK(r, tf_status_led_level(&led, 1700, &in) == false);
    }

    /* --- Unsigned wrap: boot near the 32-bit limit keeps the pattern --- */
    tf_status_led_init(&led, 0xFFFFFF00u);
    {
        tf_status_led_inputs_t in = idle();
        /* elapsed = 0x100 = 256 ms past boot -> in the boot window, slice (256 % 250)=6 < 100: on */
        TF_CHECK(r, tf_status_led_level(&led, 0x00000000u, &in) == true);
    }

    /* --- Error code: a refused UPLOAD_PROGRAM sets upload_error to its
     *     existing tf_compile_status_t value; an accepted one clears it --- */
    {
        tf_device_t dev;
        char resp[256];
        tf_device_init(&dev);
        const char *bad = "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{"
                          "\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"NOPE\",\"params\":{}}],\"connections\":[]}}";
        tf_dispatch_command(&dev, bad, strlen(bad), resp, sizeof(resp));
        TF_CHECK(r, dev.upload_error == (uint8_t)TF_COMPILE_UNKNOWN_BLOCK_TYPE);

        const char *good = "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{"
                           "\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}},"
                           "{\"id\":2,\"type\":\"END\",\"params\":{}}],"
                           "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}}";
        tf_dispatch_command(&dev, good, strlen(good), resp, sizeof(resp));
        TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
        TF_CHECK(r, dev.upload_error == 0);
    }
}
