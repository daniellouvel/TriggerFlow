# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project state

Phases 1-4 have working, tested implementations — see `README.md` for the per-phase status table. Nothing beyond that exists yet: no real ESP32-S3 HAL port (Phase 6, gated behind Phase 5), no PCB, no real transport connecting the PC editor to a device (there is no hardware to connect to yet).

**PC editor** (`pc-editor/`, Vite + React + TypeScript + `@xyflow/react`):
```
cd pc-editor
npm install
npm run dev          # dev server
npx tsc -b --noEmit  # type-check
npm run lint         # oxlint
```

**Firmware** (`firmware/`, portable C, no ESP-IDF dependency by design — engine in `engine/`, protocol in `protocol/`):
```
firmware/tests/run.sh   # builds with host gcc and runs all tests (engine + protocol)
```
There is an ESP-IDF v6.0 checkout already on this dev machine at `C:\esp\v6.0\esp-idf` (`export.ps1`/`export.bat` present) for when Phase 6 (real ESP32-S3 HAL port) starts — don't reinstall it, but also don't reach for it before Phase 5 is done; the roadmap order matters (see Development methodology below).

When more of the roadmap lands, keep this section current rather than letting it drift from what `README.md`'s phase table says.

## What this project is

A programmable, block-based, real-time event automaton on ESP32-S3, aimed first at high-speed/water-drop photography triggering but architected to be generic. A PC app is used only to design a sequence as a node graph and upload it; the ESP32-S3 then runs it **fully autonomously** — the PC is never in the real-time execution loop and is not required after upload.

Full design docs live in `docs/01-*` through `docs/10-*` (see `README.md` for the index). Read the relevant doc before making architectural decisions — this file only summarizes the constraints that cut across the whole project.

## Non-negotiable architectural constraints

These were decided deliberately during Phase 1 design and should not be silently re-derived differently by future code:

- **Timing is never PC-generated or PC-dependent.** All delays, pulses, and synchronization run on ESP32-S3 hardware peripherals (GPTimer, RMT, MCPWM, GPIO). See `docs/07-timing-esp32s3.md` for which peripheral backs which block type, and `docs/08-synchronisation.md` for the core-pinning and absolute-timestamp strategy that prevents drift between parallel branches.
- **No timing precision/jitter/latency number is asserted without a measurement.** `docs/07-timing-esp32s3.md` only cites documented Espressif peripheral *capabilities*; anything marked ⚠️ is unmeasured. Real numbers get filled into `docs/09-strategie-test-timing.md` during Phase 7 — don't promote a peripheral's theoretical spec to a guaranteed precision claim in code, comments, or UI copy.
- **Two representations of a program, never conflated:** the JSON graph (`docs/05-format-programme.md`) is the editable source of truth exchanged with the GUI; the compiled IR (fixed-size tables, no dynamic allocation at runtime) is what the ESP32 actually executes. The GUI only ever reads/writes JSON.
- **The program graph is a directed graph, not a linear sequence.** Parallel branches (fan-out) and join points (fan-in, on multi-input nodes) are first-class. Any editor UI must make adding a parallel branch an easy, discoverable interaction — not just something the JSON format happens to support (see `docs/05-format-programme.md` §5.2, `docs/08-synchronisation.md` §8.3).
- **Specialized blocks (VALVE, FLASH TRIGGER, CAMERA TRIGGER, LASER, SOLENOID, STROBE) are software abstractions over generic I/O**, never separate hardware paths (`docs/03-architecture-materielle.md` §3.3, `docs/06-moteur-de-blocs.md` §6.3). Adding a new specialized block must not require touching the HAL.
- **Engine/GUI separation is strict.** The ESP32 execution engine must build and be testable headless, with no dependency on the GUI or protocol layer (`docs/02-architecture-logicielle.md`). Comms (Core 0) and the real-time scheduler (Core 1) are separate; the engine never blocks on a PC round-trip.
- **Block type names and protocol command names are invariant English identifiers, not user-facing text** (`"DELAY"`, `"VALVE"`, `CONNECT`, `GET_INFO`, JSON field names like `channel`/`duration`). Never translate or localize these — they are the machine-to-machine contract (`docs/05-format-programme.md`, `docs/04-protocole-communication.md`).
- **GUI text is French-first but must be i18n-ready from the start**: every user-visible string goes through a translation key resolved against a resource table (only `fr.json` needs to exist for now), never hard-coded in component code. Full pattern in `docs/10-internationalisation.md`. This does not apply to the mockup HTML, which is allowed to hard-code French for quick iteration.
- **Electrical safety boundary**: no GPIO ever drives a load or external device directly — always GPIO → driver/opto-isolation → MOSFET/isolated stage → load, with a separate supply for loads (`docs/03-architecture-materielle.md` §3.4). Don't add example/test code that bypasses this, even for a "quick test."
- **Blocks needing undecided semantics are rejected, not guessed at.** LOOP, COUNTER, VARIABLE, IF, COMPARE, AND, OR, NOT need a value-carrying wire model / variable storage / loop bookkeeping that hasn't been designed yet. `firmware/protocol/src/tf_program_compiler.c` returns `TF_COMPILE_UNKNOWN_BLOCK_TYPE` for these rather than silently misinterpreting them — don't "fix" that by bolting on a quick behavior; design the semantics first (with the user), then implement.
- **Wire protocol CRC is CRC-16/CCITT-FALSE**, pinned in `docs/04-protocole-communication.md` §4.3 and implemented identically in `firmware/protocol/src/tf_framing.c` and `pc-editor/src/protocol/framing.ts` (both verified against the same known test vector). Don't switch variants without updating both sides and re-verifying the shared vector.

## Development methodology

Phases are gated — see the table in `docs/01-architecture-globale.md`. Don't jump ahead (e.g. don't start PCB/enclosure work while the PC block engine or ESP32 runtime is unvalidated), and don't add hardware-specific timing claims before the corresponding Phase 7 measurement exists.
