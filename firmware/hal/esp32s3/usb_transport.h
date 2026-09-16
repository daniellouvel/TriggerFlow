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
 * device from the engine's own task/ISR while this is installed. */
void usb_transport_init(tf_device_t *dev);

#endif /* TF_USB_TRANSPORT_H */
