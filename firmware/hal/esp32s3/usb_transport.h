#ifndef TF_USB_TRANSPORT_H
#define TF_USB_TRANSPORT_H

#include "tf_commands.h"

/*
 * USB CDC transport (docs/04-protocole-communication.md §4.1: "Transport
 * principal (Phase 4) : USB CDC natif" -- the ESP32-S3's own USB-OTG
 * peripheral, no external USB-serial chip). This is the firmware-side
 * counterpart to pc-editor/src/protocol/serialTransport.ts.
 *
 * Compile-verified only against ESP-IDF v6.0 and the
 * espressif/esp_tinyusb managed component (2026-09-17) -- same status as
 * hal_esp32s3.c: never run against a real USB host, no board yet.
 */

/* Hooks the caller supplies so this transport can cooperate with the
 * engine without knowing anything about it -- same principle as
 * hal_esp32s3_register_input_callback(): the transport stays HAL/engine-
 * agnostic and main.c provides the glue. All three run on the TinyUSB
 * task (Core 0), and any may be NULL.
 *
 * `lock`/`unlock` bracket the tf_dispatch_command() call: the command
 * lock, so that USB, the web page and the board task send one command at a
 * time. Since 2026-12-02 it is no longer the engine lock: the dispatcher
 * takes that one itself, as briefly as each command allows (see
 * tf_device_t.engine_lock). A command mutates the very Scheduler/Graph
 * that the engine task on Core 1 is concurrently advancing (UPLOAD_PROGRAM
 * replaces the whole node table underneath it, STOP frees every context),
 * which is why the engine lock exists at all.
 *
 * `after_dispatch` is called once the command has been dispatched and
 * the lock released -- its job is re-arming the real GPTimer alarm after
 * a command that can change what the scheduler waits on (UPLOAD_PROGRAM,
 * START, RESUME, ...). Found missing on real hardware 2026-09-17: only
 * main.c's hardcoded boot-time demo ever armed the first alarm, so a
 * program uploaded and started for real over USB would run its first
 * block (logged fine) then sit on its first DELAY forever. */
typedef struct {
    void (*lock)(void *ctx);
    void (*unlock)(void *ctx);
    void (*after_dispatch)(void *ctx);
    void *ctx;
} usb_transport_hooks_t;

/* Installs the TinyUSB CDC-ACM stack and wires it to `dev`: every
 * complete incoming frame is handed to tf_dispatch_command() and the
 * response is framed and written back. All of this runs from the TinyUSB
 * device task, pinned to Core 0 per docs/08-synchronisation.md's
 * comms/engine core split. `hooks` may be NULL for a build with no
 * engine task to coordinate with. */
void usb_transport_init(tf_device_t *dev, const usb_transport_hooks_t *hooks);

/* True while a PC has the CDC serial port open (DTR set). Read by the status
 * LED (2026-12-01); safe to call from any task. */
bool usb_transport_connected(void);

#endif /* TF_USB_TRANSPORT_H */
