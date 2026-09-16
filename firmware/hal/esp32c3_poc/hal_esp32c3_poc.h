#ifndef TF_HAL_ESP32C3_POC_H
#define TF_HAL_ESP32C3_POC_H

/*
 * THROWAWAY proof-of-concept HAL -- NOT the project's target chip, NOT
 * `hal/esp32s3/`. Written 2026-09-17 to answer one question with real
 * hardware instead of assumptions: does the portable engine/protocol
 * code (zero changes here) actually run correctly on real silicon, and
 * what does its timing look like when driven by a real hardware-backed
 * clock instead of the host mock?
 *
 * Chosen because it's the board physically on hand while waiting for the
 * project's real ESP32-S3 target to arrive (see firmware/README.md).
 * Known, accepted differences from the eventual hal/esp32s3/:
 *   - hal_pulse_output() busy-waits instead of arming RMT (see its own
 *     comment) -- unacceptable for the real port, fine for this one-off.
 *   - hal_analog_read() is a stub (returns 0) -- COMPARE isn't exercised
 *     by this test.
 *   - Only 4 channels are mapped, to GPIO4-7 (chosen to avoid strapping
 *     pins 0/3/45/46, native-USB pins 19/20, and the flash/PSRAM pin
 *     range 26-37 -- see docs/03-architecture-materielle.md and the
 *     project's board-selection discussion for sources).
 *
 * Delete this whole directory once hal/esp32s3/ exists and is validated
 * on the real target -- it has done its job by then.
 */

#define TF_ESP32C3_POC_MAX_CHANNELS 4

void hal_esp32c3_poc_init(void);

#endif /* TF_HAL_ESP32C3_POC_H */
