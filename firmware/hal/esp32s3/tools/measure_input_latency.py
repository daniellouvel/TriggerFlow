#!/usr/bin/env python3
"""Measure the input->reaction latency of the critical path, using the
board as its own test bench via a single jumper wire.

This is THE number that decides whether the device is usable for
high-speed photography: how long after a photogate edge does the flash
actually fire, and -- far more importantly -- how much does that delay
vary from shot to shot. A constant offset can be compensated with a
DELAY block; jitter cannot, and it is what makes two frames of the same
series differ.

  Wiring:  a single jumper from GPIO4 to GPIO5. Nothing else.

               GPIO4 (output, stimulus) ──────┐
                                              │
               GPIO5 (input, photogate)  ─────┘

How it works: the program fans out into two branches. One parks on a
PHOTOGATE waiting for a rising edge on GPIO5; the other waits 20ms (so
the first branch is certainly armed) then drives GPIO4 high. The jumper
turns that into a real electrical edge on GPIO5, and the firmware's own
1us timestamps give the delay between the two.

What it measures: GPIO write -> pad -> GPIO interrupt -> ISR ->
xQueueSendFromISR -> engine task wakes -> scheduler_on_input_event.
That is the whole ISR-to-reaction path, which is a DIFFERENT code path
from the steady-state per-block cost, and the one that matters here.

What it does NOT measure: the electrical output at the far end (when the
flash pin actually moves). That still needs a scope -- see
docs/09-strategie-test-timing.md. Treat these numbers as a lower bound
on the real end-to-end latency, and as a good estimate of the jitter.

Usage:  python measure_input_latency.py --port COM16 [-n 200]
"""
import argparse
import statistics
import time

import serial

from hardware_smoke_test import cmd, upload, log_events

# Channel names are interned in first-seen order over the nodes array,
# and that index picks the pin (0 -> GPIO4, 1 -> GPIO5). The node order
# below is therefore load-bearing: "OUT" must appear before "IN".
PROGRAM = {
    "version": 1,
    "name": "latency_loopback",
    "nodes": [
        {"id": 1, "type": "START", "params": {}},
        {"id": 2, "type": "DELAY", "params": {"duration": 20, "unit": "ms"}},
        # interns "OUT" first -> index 0 -> GPIO4 (the stimulus)
        {"id": 3, "type": "DIGITAL_OUTPUT", "params": {"channel": "OUT", "state": "on"}},
        # interns "IN" second -> index 1 -> GPIO5 (the jumper's far end)
        {"id": 4, "type": "PHOTOGATE", "params": {"channel": "IN", "edge": "rising"}},
        {"id": 5, "type": "END", "params": {}},
        {"id": 6, "type": "END", "params": {}},
    ],
    "connections": [
        {"from": {"node": 1, "port": "out"}, "to": {"node": 4, "port": "in"}},
        {"from": {"node": 1, "port": "out"}, "to": {"node": 2, "port": "in"}},
        {"from": {"node": 2, "port": "out"}, "to": {"node": 3, "port": "in"}},
        {"from": {"node": 3, "port": "out"}, "to": {"node": 5, "port": "in"}},
        {"from": {"node": 4, "port": "out"}, "to": {"node": 6, "port": "in"}},
    ],
}


def one_sample(ser):
    """Returns the latency in microseconds, or None if no edge arrived."""
    # STOP frees every context from the previous run AND writes OUT's
    # safe state (low), which is what re-arms the rising edge for the
    # next pass. Without it the pin would already be high.
    cmd(ser, {"cmd": "STOP"})
    log_events(ser)  # drain
    if not cmd(ser, {"cmd": "START"}).get("ok"):
        return None
    time.sleep(0.06)  # 20ms arm delay + margin
    events = log_events(ser)
    stimulus = next((e for e in events
                     if e["kind"] == "output" and e.get("channel") == "OUT" and e["value"] == 1), None)
    reaction = next((e for e in events if e["kind"] == "input"), None)
    if stimulus is None or reaction is None:
        return None
    return reaction["tick"] - stimulus["tick"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True, help="the native USB CDC port, e.g. COM16")
    ap.add_argument("-n", type=int, default=200, help="number of samples (default 200)")
    args = ap.parse_args()

    ser = serial.Serial(args.port, 115200, timeout=2)
    time.sleep(0.3)
    cmd(ser, {"cmd": "CONNECT"})
    reply = upload(ser, PROGRAM)
    assert reply.get("ok"), reply

    samples, misses = [], 0
    for i in range(args.n):
        v = one_sample(ser)
        if v is None:
            misses += 1
            if misses == 5 and not samples:
                print("\nAucun front détecté sur les 5 premiers essais.")
                print("Vérifie le strap entre GPIO4 et GPIO5 -- c'est la cause la plus probable.")
                ser.close()
                return
        else:
            samples.append(v)
        if (i + 1) % 25 == 0:
            print(f"  {i + 1}/{args.n} …")
    ser.close()

    if not samples:
        print("Aucune mesure exploitable.")
        return

    samples.sort()
    p95 = samples[min(len(samples) - 1, int(len(samples) * 0.95))]
    print(f"\nLatence front d'entrée -> réaction du moteur, n={len(samples)}"
          + (f" ({misses} essais sans front)" if misses else ""))
    print(f"  min      {samples[0]:>8} us")
    print(f"  médiane  {int(statistics.median(samples)):>8} us")
    print(f"  p95      {p95:>8} us")
    print(f"  max      {samples[-1]:>8} us")
    if len(samples) > 1:
        print(f"  écart-type {statistics.stdev(samples):>6.1f} us")
    print(f"  amplitude {samples[-1] - samples[0]:>7} us  <- c'est ce chiffre qui compte")
    print("\nÀ 2,4 m/s (goutte tombée de ~30 cm), 1 ms = 2,4 mm de déplacement.")
    print(f"  amplitude équivalente : {(samples[-1] - samples[0]) * 2.4 / 1000:.3f} mm")
    print("\nMesure interne (horodatages firmware), pas une mesure à l'oscilloscope.")


if __name__ == "__main__":
    main()
