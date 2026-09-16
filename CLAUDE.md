# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project state

Phases 1-4 have working, tested implementations — see `README.md` for the per-phase status table. There is still no PCB and no ESP32-S3 board on hand, so nothing has run on real target silicon. Two pieces of board-independent groundwork got done anyway while waiting for a board to arrive (2026-09-17), both **compiled/wired but never exercised against real hardware**: `firmware/hal/esp32s3/` compiles cleanly against real ESP-IDF v6.0 (Phase 6 HAL code, verified by `idf.py build` only), and `pc-editor/src/protocol/serialTransport.ts` wires the editor's Connecter/Envoyer/Démarrer/Arrêter buttons and its I/O monitor/log panels to a real Web Serial connection. See the constraints list below for what each of those does and doesn't prove.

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
- **Conditions read hardware directly; there is no value-carrying wire model.** Decided 2026-09-16: IF/AND/OR/NOT read one or two digital channels directly (`hal_digital_read`); COMPARE reads one analog channel (`hal_analog_read`) against a literal threshold. None of them chain off another logic block's output the way a real circuit would — that would need a new wire concept this project doesn't have. They use a new scheduler primitive, `EXEC_BRANCH` (block.h/scheduler.c): exec() sets `ctx->chosen_port` and the scheduler takes exactly that one out edge, never fanning out to the others the way `EXEC_CONTINUE` does.
- **LOOP/COUNTER repeat via a real back-edge, no VARIABLE block.** Decided 2026-09-16: LOOP/COUNTER are `join_capable` (upstream entry + the body's back-edge both land on their single "in") but NOT barrier joins — `descriptor->counting_gate` makes the scheduler run `exec()` on every arrival instead of waiting for both. Each runs its own counter (`scheduler_bump_counter`, keyed by node index) and branches "continue" while `count <= repeat_count`, else "done". There is still no general-purpose VARIABLE storage — don't add one to make some other block work; that needs its own decision.
- **Blocks still needing undecided semantics are rejected, not guessed at.** VARIABLE and anything requiring real value-carrying wires between logic blocks: `firmware/protocol/src/tf_program_compiler.c` returns `TF_COMPILE_UNKNOWN_BLOCK_TYPE` for these rather than silently misinterpreting them — don't "fix" that by bolting on a quick behavior; design the semantics first (with the user), then implement.
- **A block with >1 named output port (`outs > 1`, e.g. IF's true/false) gets one `out_edges[]` slot per port, indexed by port position — never positional append.** Only a single generic `"out"` port (`outs == 1`) uses append-and-fan-out. Mixing these up silently breaks EXEC_BRANCH (see `tf_program_compiler.c`'s port_slot logic and `TF_NO_EDGE`, the "port left unwired" sentinel — 0 is a valid node index, so an unset edge can't be represented as 0).
- **STOP/RESET force each output channel to a configurable safe state; PAUSE/RESUME preserve exact remaining time.** Decided 2026-09-16. `scheduler_stop_all` writes `Graph.channel_safe_state` (populated by `tf_program_compiler.c` from each level-holding output block's `safeState` param, default off/de-energized) to every channel with `channel_has_safe_state` set — momentary pulses (FLASH_TRIGGER etc.) are excluded, they return to idle on their own. `scheduler_pause`/`scheduler_resume` shift every `CTX_WAITING_TIMER` context's `wait_until_tick` forward by the elapsed pause duration (no new per-context field needed); an input event arriving while paused is missed, not queued — a deliberately simpler behavior than the timer case. `RESUME` is a new command, not in `docs/04-protocole-communication.md`'s original table — it had to be added so PAUSE has a way back.
- **A hand-built `Graph` (test fixtures, never `tf_program_compiler.c` output) must `memset` itself before use if it will reach `scheduler_stop_all`.** `Graph` carries fixed-size safe-state arrays now; field-by-field initialization (`g.nodes = ...; g.node_count = ...;`) leaves them as garbage stack memory otherwise.
- **Channels only exist as a byproduct of compiling a specific program.** There is no channel registry independent of an uploaded program (decided/accepted 2026-09-17) — `GET_INPUTS`/`SET_OUTPUT` only know about channels the *currently loaded* program interned (`Graph.channel_names`/`channel_is_input`/`channel_is_analog`). Testing an I/O channel before any upload isn't possible yet; don't "fix" that by inventing a standalone registry without deciding it with the user first — it belongs with the real GPIO pin mapping in Phase 6 anyway.
- **The debug event log (`firmware/engine/tf_event_log.c`) is JSON over `GET_LOG`, not the binary event frame envisioned in `docs/04-protocole-communication.md` §4.3.** A deliberate simplification (2026-09-17), not a forgotten requirement — revisit only if event volume becomes a measured bandwidth problem, not a hypothetical one.
- **No software simulation of the controller.** Decided 2026-09-17, explicitly asked rather than assumed: don't duplicate the engine in TypeScript or stand up an Emscripten/WASM build of the C firmware to work around the lack of hardware. Don't build either of those without raising it again first. This is separate from the transport itself: `pc-editor/src/protocol/serialTransport.ts` wires the editor's Connecter/Envoyer/Démarrer/Arrêter buttons to a real Web Serial connection (same day) — that's just the PC-side connection/framing code (already written and tested), not a simulated device. There is still nothing on the other end without a board plugged in, so it has never been exercised end-to-end against real firmware.
- **`hal/esp32s3/` compiles cleanly against real ESP-IDF v6.0 headers/APIs** (verified 2026-09-17 via `idf.py set-target esp32s3 && idf.py build`) but has **never run on actual S3 silicon** — no reference board was available yet. Don't treat a clean compile as a validated timing/behavior claim; `docs/09-strategie-test-timing.md` measurements still come only from the throwaway `hal/esp32c3_poc/` run on different (wrong-target) hardware.
- **Wire protocol CRC is CRC-16/CCITT-FALSE**, pinned in `docs/04-protocole-communication.md` §4.3 and implemented identically in `firmware/protocol/src/tf_framing.c` and `pc-editor/src/protocol/framing.ts` (both verified against the same known test vector). Don't switch variants without updating both sides and re-verifying the shared vector.

## Development methodology

Phases are gated — see the table in `docs/01-architecture-globale.md`. Don't jump ahead (e.g. don't start PCB/enclosure work while the PC block engine or ESP32 runtime is unvalidated), and don't add hardware-specific timing claims before the corresponding Phase 7 measurement exists.
