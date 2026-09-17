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

/* Installs the TinyUSB CDC-ACM stack and wires it to `dev`: every
 * complete incoming frame is handed to tf_dispatch_command() and the
 * response is framed and written back. All of this runs from the TinyUSB
 * device task, pinned to Core 0 per docs/08-synchronisation.md's
 * comms/engine core split -- never call tf_dispatch_command for this
 * device from the engine's own task/ISR while this is installed.
 *
 * `on_dispatch`, if non-NULL, is called after every dispatched command
 * (from the same TinyUSB task). This transport has no idea what a
 * scheduler or a hardware timer is -- it stays HAL/engine-agnostic like
 * hal_esp32s3_register_input_callback()'s pattern -- so re-arming the
 * real GPTimer alarm after a command that can change what the scheduler
 * is waiting on (UPLOAD_PROGRAM, START, RESUME, ...) is the caller's
 * job. Found missing on real hardware 2026-09-17: only main.c's
 * hardcoded boot-time demo ever armed the first alarm; a program
 * uploaded and started for real over USB would run its first block
 * (logged fine) then sit on its first DELAY forever, because nothing
 * told the GPTimer to actually fire for it. */
void usb_transport_init(tf_device_t *dev, void (*on_dispatch)(void));

#endif /* TF_USB_TRANSPORT_H */
