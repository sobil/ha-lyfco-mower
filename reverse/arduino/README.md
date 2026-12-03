# STM32duino mower firmware

Open [SmartMowerBench.ino](SmartMowerBench/SmartMowerBench.ino) in Arduino IDE
with the STM32 MCU-based boards package. Select **Generic STM32F1 series** and
**Generic F103VCTx** (STM32F103VCT6) for the compile target. The sketch has
standard `setup()` and `loop()` entry points; `setup()` opens `Serial3`
(VERIFIED: the wireless link is USART3 — PB10 TX / PB11 RX — not
STM32duino's default unqualified `Serial`, which maps to USART1 on this
board variant) at 115200 baud (the channel-0 UART rate the app's
`SearchAck` reports, and the exact baud literal decoded from the
firmware's own USART3 init call), initializes the drive-motor, blade,
bump-switch, and boundary-wire I/O, and `loop()` feeds incoming bytes to
the protocol parser, ticks the automatic-mode and manual-drive
dispatchers, and applies any resulting wheel-target/blade change to
hardware.

## What this implements

`src/` is split into evidence tiers. Each is as strong as its source, not
stronger — see `reverse/STM32_DRIVER_PIN_INFERENCE.md` for the full
derivation of every claim below, including two methodology corrections
that apply to several claims this file made in earlier revisions (see
below).

- **Confirmed wire formats** (`uart_protocol.*`, `mower_status.*`): the
  frame envelope, CRC, and the exact `W`/`F`/`R`/`S`/`T` body layouts are
  taken directly from `custom_components/lyfco_mower/protocol.py`, the
  integration tested against a real E1750. `command_dispatch.*` mirrors
  that client's read/write/reply-count pattern exactly. `O`/`N` (password)
  are documented only as marks; no body format is confirmed, so they are
  deliberately left unhandled.
- **Confirmed firmware behavior, resolved from the binary**
  (`motor_output.*`, `blade_output.*`, `bump_debounce.*`/
  `bump_switch_input.*`, `boundary_filter.*`/`boundary_wire_input.*`,
  `wheel_ramp.*`, `automatic_sequencer.*`, `bump_sequencer.*`,
  `manual_drive.*`, `home_wire_sequencer.*`, `home_bump_recovery.*`,
  `dock_approach.*`, and the `Y5`/`Y8` gating in `mower_state.cpp`): the
  real motor driver pins and timer, the direction-sign convention, the
  wheel-mixer family's true single-argument sticky-state semantics
  (including `FUN_0800be24`, a third mixer primitive this project
  previously — wrongly — called dead code), two complete automatic-mode
  control algorithms (a 5-phase boundary-seeking sequencer and a 7-phase
  bump-recovery sequencer), the real manual-drive dispatcher for
  Y1/Y2/Y3/Y4 (ramped forward/reverse, timed 200-tick pivot turns), Y8
  (blade toggle) **and the blade's real GPIO** (PD3, with a confirmed
  500-tick coast-down delay re-armed on every tick dock-approach spends
  in its entry phase), **the four
  real bump-switch GPIO pins** (PE8/PE9/PE10/PE11, majority-vote
  debounced, feeding both bump sequencers' `bump_flag_a`/`bump_flag_b`),
  **the real boundary-wire ADC pins and filter** (PA1/PC2, each a
  16-sample rolling average over ADC1's continuous 6-channel DMA scan,
  feeding `automatic_sequencer.cpp`'s `boundary_signal_a`/`b`), **Y5
  enabling the blade** (found via the real top-level activity
  dispatcher), and the complete return-to-dock orchestrator (a dedicated
  home-journey bump-recovery variant, plus a ~14-state dock-approach
  machine covering zone classification, the final approach, and arrival
  detection) are all resolved from the firmware binary and implemented
  with host tests validating them against the decompiled constants.
  **What stays unconfirmed**: which physical wheel each motor channel
  drives, the PWM's exact magnitude-to-speed proportionality, the exact
  I2C-style compass protocol on PB6 (SCL)/PB7 (SDA) — those pins are
  confirmed (open-drain output configuration), the register protocol is
  not — the purpose of 3 other confirmed-but-unread ADC1 channels
  (PA2/PC1/PC3 — PC0 now has a confirmed consumer tied to the blade's
  coast-down timer, plausibly a blade sensor, though its exact physical
  meaning isn't confirmed), and the 6 dock-approach zone-classification
  thresholds — this project exposes those as named inputs rather than
  wiring them to guessed pins. Lift the wheels clear of
  the ground before the first powered test regardless.
- **Inferred firmware policy** (`mower_state.*`'s activity transitions
  beyond the confirmed facts above): what Idle/Returning mean is still
  this project's own reasonable default. `V` replies with `307` from the
  candidate image's version handler, not a confirmed installed version.

**A methodology correction, important for trusting anything else in this
file:** earlier revisions of this document declared the manual Y3/Y4
steering consumer and the blade's hardware reflection "searched for and
confirmed absent," and separately declared most of a local button/LCD
menu system "confirmed dead code." Both claims were built on Ghidra's
auto-analysis, which — it turns out — left two large address ranges
(~9.2KB and ~7.2KB) completely un-disassembled: not mis-decompiled,
genuinely zero instructions in the listing, even though real, reachable
code lives there. Forcing disassembly open in exactly those ranges found
the real manual-drive dispatcher and the blade's reflection point sitting
in the first one — the two things most confidently declared absent. A
later pass similarly over-hedged on the return-to-dock sequencer, bump-
recovery variant, and dock-approach machine, reading a cosmetic Ghidra
decompiler quirk (a large function needing a second literal-pool copy of
its own constants) as a sign of unreliable decompilation; resolving every
renamed address across all of them showed it was not, and all three are
now implemented with full confidence. See
`reverse/STM32_DRIVER_PIN_INFERENCE.md`'s correction section for the full
account. The practical upshot: "no callers found" or "this trips a Ghidra
warning" from any one static analysis pass is now treated in this project
as a reason to verify further, not a reason to stop.

`home_wire_sequencer.*` (`FUN_0800d9e8`) remains implemented and tested,
but is no longer wired into `tick_return_to_dock()` — `dock_approach.*`
(`FUN_0800dd3c`) never calls it, and its real caller is almost certainly
the manual-drive dispatcher instead (see the pin-inference doc). Kept in
the codebase as a correctly separate, confirmed-real module.

**Searched for and confirmed absent, not fabricated:**
- A compass-trim subsystem was found (writing a bounded value into the
  same persistent "base" slot the sequencers use) but no confirmed reader
  connects it to steering, so it is not implemented, to avoid asserting a
  connection this pass did not establish.

**Not implemented, out of scope for a different reason:** a local
button/LCD menu system's physical input/output. The button-code reader
(`FUN_08001a38`) is confirmed live — called from the real dispatcher,
`FUN_0800d220` — but reads from an unidentified RAM mailbox with no
confirmed filler (a keypad or secondary display-board link this project
doesn't have wiring for). The LCD-rendering side (`FUN_0800916c`, called
from ~26 other functions) was previously asserted dead based on an
incomplete call-graph scan — per the correction above, treat that as
retracted pending a fresh look, not reconfirmed either way. Full detail
in `reverse/STM32_DRIVER_PIN_INFERENCE.md`.

This is a bench build with real drive-motor, blade, bump-switch, and
boundary-wire I/O, and real automatic-mode, manual-drive, and
return-to-dock control algorithms. It still cannot classify dock-approach
zones or track compass heading, and will not detect arrival at the dock
on its own (see above). Do not upload it to the mower, and lift the
wheels clear of the ground before the first powered test.

## Build verification

Every module (`uart_protocol`, `wheel_mixer`, `wheel_ramp`,
`automatic_sequencer`, `bump_sequencer`, `manual_drive`,
`home_wire_sequencer`, `home_bump_recovery`, `dock_approach`,
`mower_status`, `mower_state`, `command_dispatch`) has host tests (below)
and cross-compiles for Cortex-M3 (`arm-none-eabi-g++ -mcpu=cortex-m3
-mthumb -std=c++11 -fno-exceptions -fno-rtti`); this sandbox's bare
`arm-none-eabi-gcc` has no bundled newlib, so that check used a local
`stdint.h` shim (compiler type builtins, not shipped). `bump_debounce` and
`boundary_filter` are pure logic (no Arduino dependency) and each have
their own host test, built standalone (see below).

`motor_output.cpp`, `blade_output.cpp`, `bump_switch_input.cpp`, and
`boundary_wire_input.cpp` depend on the real STM32duino
`Arduino.h`/`HardwareTimer` API, which is not installed in this sandbox.
They were syntax-checked against a shim matching that API's documented
shape, not compiled against the real STM32duino core — build them
through Arduino IDE to actually validate them.

Run the host tests from this directory, substituting each test name below:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -ISmartMowerBench/src \
  SmartMowerBench/src/uart_protocol.cpp SmartMowerBench/src/wheel_mixer.cpp \
  SmartMowerBench/src/wheel_ramp.cpp SmartMowerBench/src/automatic_sequencer.cpp \
  SmartMowerBench/src/bump_sequencer.cpp SmartMowerBench/src/manual_drive.cpp \
  SmartMowerBench/src/home_wire_sequencer.cpp SmartMowerBench/src/home_bump_recovery.cpp \
  SmartMowerBench/src/dock_approach.cpp \
  SmartMowerBench/src/mower_status.cpp SmartMowerBench/src/mower_state.cpp \
  SmartMowerBench/src/command_dispatch.cpp \
  tests/<name>_test.cpp -o /tmp/<name>_test && /tmp/<name>_test
```

`<name>` is one of: `uart_protocol`, `wheel_mixer`, `wheel_ramp`,
`automatic_sequencer`, `bump_sequencer`, `manual_drive`,
`home_wire_sequencer`, `home_bump_recovery`, `dock_approach`,
`mower_status`, `mower_state`, `command_dispatch`.

`bump_debounce` and `boundary_filter` are pure logic with no dependency
on the other modules; build and run each standalone:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -ISmartMowerBench/src \
  SmartMowerBench/src/bump_debounce.cpp \
  tests/bump_debounce_test.cpp -o /tmp/bump_debounce_test && /tmp/bump_debounce_test

c++ -std=c++11 -Wall -Wextra -Werror -pedantic -ISmartMowerBench/src \
  SmartMowerBench/src/boundary_filter.cpp \
  tests/boundary_filter_test.cpp -o /tmp/boundary_filter_test && /tmp/boundary_filter_test
```
