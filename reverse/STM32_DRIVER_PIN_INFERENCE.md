# STM32 motor-driver and control-loop reconstruction

This file tracks firmware evidence with explicit confidence levels. Facts
are either resolved directly from the firmware binary (address literal
pools, cross-checked against the STM32F103 RM0008 register map) or
transcribed from the decompiled control flow; inference beyond that is
labeled as this project's own policy, not a firmware fact.

Reproduce the address resolution with `reverse/scripts/resolve_dat_symbols.py
<firmware.AES> reverse/source-tree/src`.

## VERIFIED: motor driver

Resolving the literal pool in `FUN_0800b8e4` (motor peripheral init) and
`FUN_0800bbfc` (the function that ramps and applies the wheel-mixer's
targets to hardware) against `SmartMowerPlusV3.0.7.AES` gives:

| Role | Port/pin | Evidence |
| --- | --- | --- |
| Motor A enable | PE3 | `FUN_0800bbfc` sets GPIOE bit 3 (`0x8`) unconditionally on every update |
| Motor A direction | PE4 | GPIOE bit 4 (`0x10`) set when target speed is negative, cleared otherwise |
| Motor A PWM | TIM4 CH4 (PB9, no remap) | value written via `FUN_080111e4`, which writes `+0x40` = `CCR4`; `FUN_0800b8e4` configures GPIOB bit 9 as an AF output |
| Motor B enable | PE2 | GPIOE bit 2 (`0x4`) set unconditionally |
| Motor B direction | PD4 | GPIOD bit 4 (`0x10`) set when negative, cleared otherwise |
| Motor B PWM | TIM4 CH3 (PB8, no remap) | `FUN_080111e0` writes `+0x3c` = `CCR3`; GPIOB bit 8 configured as AF output |

TIM4 PSC=3, ARR=720 (0x2d0); OC3M/OC4M = PWM mode 2 (both channels
configured identically, from the same `{0x70,1,0,0}` struct in
`FUN_0800b8e4`). The CCR write is the raw clamped wheel target when `>= 0`,
or `target + 720` when negative, with the direction GPIO set accordingly.

**Direction sign is confirmed** by comparing multiple automatic-mode
phases that are unambiguously forward or reverse by context: every phase
that is contextually forward motion uses a non-negative wheel target,
every phase that is contextually backing away from an obstacle uses an
explicitly negative one, consistently across `FUN_0800c004` and
`FUN_0800cdf4`. Negative wheel target = reverse = direction GPIO HIGH;
non-negative = forward = direction GPIO LOW — exactly what
`reverse/arduino/SmartMowerBench/src/motor_output.cpp` implements.

**Not confirmed:**
- Which physical wheel (left/right) Motor A vs Motor B drives. This is
  external wiring, not something firmware logic encodes — the one
  candidate signal that could have disambiguated it, the shared odometer
  read `FUN_0800b8b0` (`return *DAT_0800b8b8;`), turns out to be a single
  counter, not per-wheel. Needs the wheels lifted and powered briefly.
- Whether CCR magnitude is monotonic with speed (the CCxP polarity bit
  could not be isolated from Ghidra's overlapping bit-shift
  reconstruction of CCER).
- The blade relay/driver's GPIO pin. The `Y8` toggle only ever updates a
  RAM flag (`FUN_0800bdc0`); no function in the complete, closed-call-graph
  decompiled set (254 functions, zero unresolved calls) reads that flag
  back out to a GPIO register. This was checked specifically, not assumed.
- Which manual command (`Y3`/`Y4`) steering actually drives. `FUN_0800a630`
  writes a pending-action code for them, but nothing in the complete
  decompiled set reads it back — checked by tracing every function sharing
  its control struct and every wheel-mixer call site in the whole corpus.
- A hunt through the Cortex-M vector table for real (non-stub) interrupt
  handlers that might have held this missing logic found several real
  handlers, but none turned out to be it: some pointed to code reachable
  from nowhere in the confirmed call graph (likely vestigial), and others
  resolved to addresses outside the firmware image entirely (likely stale
  vector-table slots from a build where interrupts were reconfigured at
  runtime rather than statically). This firmware does not appear to route
  live interrupts through the static Flash vector table at the assumed
  base address.

## VERIFIED: the wheel-mixer family's real argument semantics

`FUN_0800bae8`, `FUN_0800bb74`, and `FUN_0800b778` each take only **one**
argument in their own decompiled signatures — not the two-argument
`(base, steering)` pair this project originally modeled from call-site
appearances. Call sites frequently show a second value (often a shared
"trim" variable), but checking the function body shows it is dead: these
functions all operate on two **persistent globals**, not per-call
arguments:

- `FUN_0800bae8(steering)` sets a persistent "steering" global
  (`DAT_0800bb60` / `DAT_0800b8a0`, same RAM address in every caller) and
  recomputes `(base+steering, base-steering)` (clamped ±650) from it and
  whatever "base" currently holds.
- `FUN_0800bb74(base)` sets a persistent "base" global
  (`DAT_0800bb64` / `DAT_0800bbe8`, same RAM address) and recomputes the
  same pair from it and whatever "steering" currently holds.
- `FUN_0800b778(direction, rate, limit)` ramps "base" toward a one-sided
  target at the given rate and recomputes the pair the same way; it has no
  steering argument of its own.
- `FUN_0800be24` writes a *different* pair of globals that nothing else in
  the corpus ever reads — confirmed dead/vestigial.

**Checking every `FUN_0800bae8` call site in the corpus**: the argument is
always literal `0`, with exactly one exception — `FUN_0800cdf4`'s final
pivot phase calls it with `-100`. Because steering is a persistent global,
that `-100` is still in effect when the very next call (a `FUN_0800b778`
ramp) recomputes the output in the same tick — this is the one case in the
whole corpus where "only the last call in a phase matters" would have been
wrong, and `reverse/arduino/SmartMowerBench/src/wheel_ramp.{h,cpp}` models
the sticky state explicitly to reproduce it.

## CORRECTION: the "main loop" and "dead menu system" claims below were wrong

This section originally claimed `FUN_0800d0e4` was a self-contained
~9.2KB main loop, and that most of a ~10-function "menu family" was
confirmed dead code. Both claims were built on a real but misdiagnosed
signal: Ghidra's own auto-analysis left large address ranges completely
un-disassembled (not mis-decompiled — genuinely zero instructions in the
listing), so "no named function starts in this gap" was misread as "no
code here" instead of "the tool didn't look here." Forcing disassembly
open (clear + re-disassemble + seed `CreateFunctionCmd` from `push{..,lr}`
prologues and confirmed `BL` targets) found that the firmware's **real
manual-drive dispatcher (Y1/Y2/Y3/Y4) and its return-to-dock sequencer**
were sitting inside exactly the range this project had called "the main
loop" — i.e. the two things this project most confidently declared absent
("no manual-steering consumer was found", "blade control stays
software-only") were simply hiding in a blind spot. See "VERIFIED: the
real manual-drive dispatcher and blade reflection" and "FOUND: a
return-to-dock sequencer" below for what was actually there. The corrected
call-graph picture:

- `FUN_0800d0e4` is a small (~284-byte) watchdog/stall-timeout check, not
  a main loop. The ~9.2KB address range after it contains several more
  real functions Ghidra never named: `FUN_0800d220` (keypad read, LCD
  refresh cycling, and a low-battery/schedule-triggered auto-return-home
  transition), `FUN_0800d7ec` (manual drive), `FUN_0800d9e8`/`FUN_0800dd3c`/
  `FUN_0800ea34` (return-to-dock navigation), confirmed by forcing
  disassembly across the gap and decompiling what appeared.
- Both automatic-mode sequencers (`FUN_0800c004`, `FUN_0800cdf4`) remain
  confirmed live — `FUN_0800c480` (itself called from `FUN_0800d220`'s
  return-to-dock logic, not a "main loop") calls `FUN_0800cdf4`, and
  `FUN_0800c004` is called from the normal mowing dispatch path — the
  direct-caller evidence just needed the corrected caller identified.
- `FUN_08001a38` (button-code reader) is still genuinely called, now from
  the correctly-identified `FUN_0800d220`, with the same caveat as before:
  its input is an unidentified RAM mailbox with no confirmed filler.
- The "~7 of 10 confirmed dead" LCD/menu claim needs real walking-back:
  `FUN_0800916c` (a confirmed LCD-render function, found in a second,
  separate ~7.2KB gap at 0x08008728-0x0800a3fc) is called from **every
  one** of the functions this project previously called dead
  (`FUN_080029f4`, `FUN_080034a0`, `FUN_0800368c`, and about twenty more
  between there and `FUN_08008728`), 46 call sites in total. Whether that
  whole cluster is itself ever reached from the true entry point was not
  re-settled (the "zero BL/B.W callers" finding for `FUN_08008728`/
  `FUN_0800a3fc` specifically still holds even after also checking
  unconditional tail-call `B.W` branches, not just `BL`) — but given how
  wrong "no code in this address range" turned out to be twice over in
  this same investigation, treat the menu-system "confirmed dead" claim as
  retracted pending further work, not reconfirmed.

## VERIFIED: the real manual-drive dispatcher and blade reflection

`FUN_0800d7ec`, found inside the address range above, is the real
consumer of Y1 (forward), Y2 (reverse), Y3 (left), and Y4 (right) — the
exact thing this project had searched for and declared absent. It reads a
pending-action-code mailbox (RAM `0x20000366`, the same struct field the
Y-command dispatcher `FUN_0800a630` writes `1`-`5` into for Y1/Y2/Y3/Y4/Y8)
and, unlike this project's earlier one-shot model, runs **every tick**:

- Y1/Y2 (forward/reverse): re-base from whichever of the two current wheel
  outputs is smaller (a smooth hand-off from whatever the wheels were just
  doing), then ramp the sticky mixer's `base` toward +/-full speed at a
  confirmed rate of 150 units/100 ticks (`FUN_0800b778`, same primitive as
  the automatic sequencer).
- Y3/Y4 (left/right): a **timed** pivot turn, not held-while-pressed — a
  200-tick countdown (confirmed literal) during which `FUN_0800be24` ramps
  the mixer's `steering` field at +/-150/100 ticks; once the countdown
  reaches zero, steering snaps back to 0 on its own.
- Y8 (blade): toggles a RAM flag and passes it straight into `FUN_0800bdc0`
  (`*flag ? bdc0(1) : bdc0(0)`).

**`FUN_0800be24` is not dead code** (this project's prior claim was
wrong): resolving its four RAM slots shows it reads/writes the *exact
same* steering/base/output addresses as `FUN_0800bae8`/`FUN_0800bb74`/the
mixer's output pair — it is a third, symmetric-clamped way to ramp
`steering` directly (`left=base+steering`, `right=base-steering`, each
clamped to +/-650, identical to this project's existing
`mix_left_wheel`). Implemented as `ramp_steering` in `wheel_ramp.{h,cpp}`.

**`FUN_0800bdc0`** sets one RAM flag (`0x2000029c`) and nothing else in
this function — the actual GPIO/PWM it drives was not found. What IS
confirmed: it is called with the same argument-1 at every one of these
points — entering Activity::Returning, arriving at the dock, Y8 toggling
the flag true, and a low-battery/schedule-triggered automatic transition
to return-to-dock (`FUN_0800d220`) — a pattern consistent with "stop the
blade before/while returning home," which is why this project implements
it as a blade-inhibit signal gated the same way. This is the most
defensible reading of the evidence, not a located hardware write; it could
equally be a different safety interlock that happens to correlate with
all these transitions. Implemented in
`reverse/arduino/SmartMowerBench/src/manual_drive.{h,cpp}`, with host
tests validating the ramp/timing behavior against the decompiled
constants.

**Still unresolved**: the shared "limit" argument every one of these calls
passes (`*DAT_0800d9e0`, RAM `0x200002a4`) is read at runtime and was
never resolved to a literal default anywhere in the decompiled corpus —
this project defaults it to the mixer's own hardware clamp (650) rather
than guessing a smaller configured value.

## VERIFIED and IMPLEMENTED: return-to-dock navigation

`FUN_0800d9e8` (home-journey boundary-wire-following, implemented as
`HomeWireSequencer` in `home_wire_sequencer.{h,cpp}`) and `FUN_0800ea34`
(home-journey bump/obstacle recovery, implemented as `HomeBumpRecovery` in
`home_bump_recovery.{h,cpp}`) are now implemented with the same
tested-to-the-exact-constant confidence as the two automatic-mode
sequencers below. An earlier pass in this project deferred them, reasoning
that Ghidra's "globals starting with `_` overlap smaller symbols" warning
on these two functions signaled unreliable decompilation — **that
reasoning was wrong**: resolving every one of the "renamed" addresses
(e.g. `FUN_0800ea34`'s `_DAT_0800ee44` and `_DAT_0800f208`, used in
different halves of the function) shows they consistently point at the
exact same RAM locations. The warning only means the function needed a
second literal-pool copy of the same constants — completely mundane for a
function this size, not a sign anything was misread.

**`FUN_0800d9e8` / `HomeWireSequencer`**: structurally identical to
`FUN_0800c004` (search/creep/pivot/pause) but runs TWO symmetric tracks
(A/B) selected by which of two trigger bits fired, and — unlike the mowing
sequencer — a pivot phase can hand off directly into the OTHER track's
creep phase if its trigger fires first, a real wire-following correction
rather than "find it once and back off." Confirmed tick thresholds:
100/600/1000/200; confirmed rates: -600 (decelerate-only in Search, by the
same asymmetric-clamp mechanism documented for `AutomaticSequencer`),
-500 (creep), +-200 (pivot turn), 500 (pivot/pause base decel). Its
`active` flag (`DAT_0800dd18`) resolves to the exact same address
(`0x20000036`) as `manual_drive.h`'s `suppressed` gate — confirmed, not
coincidental: this sequencer running is exactly what disables manual
driving in the real firmware.

**`FUN_0800ea34` / `HomeBumpRecovery`**: covers two independent recovery
strategies sharing one phase byte, selected by `resume_code` (2/5/10):
phases 1-6 are the SAME 7-phase shape as `BumpSequencer`
(`FUN_0800cdf4`) — confirmed by identical tick thresholds
100/350/200 — but re-tuned: a fixed -300 reverse rate instead of an input,
and the final pivot steers +150 past a +35 degree heading threshold (the
mirror image of `BumpSequencer`'s -100/-35); phases 0xa-0x1e are the same
shape as `HomeWireSequencer` with one addition (creep nudges steering
+-100 when a bump flag is set, confirmed by resolving every address in
both halves of the function). **Important structural difference from
every other sequencer in this project**: phases 1-6 are each gated by a
plain `if`, not a switch/`else if` chain, in the decompiled source — a
single tick can cascade through more than one phase's logic if a phase's
exit condition is immediately satisfied. Reproduced faithfully (see the
header comment and the host test that specifically checks for the
cascade).

**`FUN_0800dd3c`'s own body is now implemented** (`DockApproach` in
`dock_approach.{h,cpp}`) — the ~14-state dock-approach/arrival machine
beyond its unconditional call to `FUN_0800ea34` (already covered by
`HomeBumpRecovery`). Resolving every one of its ~50 RAM addresses found
no remaining ambiguous aliasing — this project's earlier "lower
confidence, under-verified fields" reasoning for deferring it was
superseded once that resolution was actually done. Its states:

- State 0 (Entry): classifies the mower's position into one of 7 zones
  (`DockZone`) by checking six `ushort` fields in sequence, first nonzero
  wins; reports `AlreadyDocked`/`StillApproaching` for zone 6 (Docked), or
  proceeds toward `ApproachReverse`.
- States 1-4 (`ApproachReverse`/`ApproachPivot`/`ApproachCreep`/
  `ApproachTimeout`): tick-count-gated transitions (451/551 ticks) using
  the same `bae8`/`b778` primitives as everywhere else, with a 2000-tick
  stuck-notification path in `ApproachTimeout`.
- States 5-9 (`ZoneDispatch`/`ZoneSettle`/`ZonePivotBack`/
  `ZonePivotForward`/`FinalApproach`): a zone-based approach sequence with
  heading-tracked pivots (confirmed tick thresholds 500/200/2000),
  culminating in `FinalApproach`'s own embedded 4-state sub-dispatch
  (`final_approach_sub`, heading thresholds at 60/-60/-90 degrees).
- States 0xa-0xc (`PostDock`/`PostDockHold`/`PivotRecover`): distance-gated
  (360/2880) transitions, including one DIRECT WHEEL OVERRIDE in
  `PostDockHold` that bypasses the normal base/steering combine entirely
  for one tick — reproduced faithfully, not simplified away.
- `Completing` (0xd): raises `DockApproachEvent::Complete`, standing in
  for the real firmware's indirect function-pointer call
  (`(*(code*)*DAT_0800ea04)(...)`) whose target is set elsewhere at
  runtime and cannot be resolved statically.
- An unconditional final check every tick, any phase: if the current
  zone's own threshold reads 0 and arrival hasn't already been signaled,
  stop immediately (`DockApproachEvent::Arrived`).

**What's modeled with deliberately different rigor than the rest of this
project, and why**: `bump_status_a`/`bump_status_b` here are genuinely
NOT booleans in the decompiled source — several comparisons check for the
specific value 1 or 2 of the same byte, not just "nonzero" (unlike
`HomeBumpRecovery`'s simpler boolean `bump_flag_a`/`bump_flag_b`, which is
how that function's OWN, simpler comparisons actually use the same kind
of field — not an inconsistency, a genuine difference in how each
function reads it). `DockApproach` keeps these as raw `uint8_t` codes
rather than reinterpreting them as booleans, to stay faithful to the
exact comparisons. `FUN_0800b8d8(500)` and `FUN_0800bdc0`'s blade-stop
calls inside `Entry`/`FinalApproach` are noted in code comments but not
wired to anything, consistent with this project having no blade output
anywhere else either. Host tests cover the clearly-verifiable transitions
(zone classification, the two early-return notifications, the
`ApproachReverse` ramp and its tick thresholds, the `ApproachTimeout`
stuck-timeout, the unconditional arrival check, `restart_requested`, and
`PivotRecover`'s completion) rather than exhaustively exercising every
nested branch of the zone-dispatch states — proportionate to this being
by far the largest and most intricate state machine in this project, not
a sign anything in it is unverified at the address-resolution level.

`HomeWireSequencer` (`FUN_0800d9e8`, `home_wire_sequencer.{h,cpp}`)
remains implemented and tested, but is **not** wired into
`tick_return_to_dock()` any more — `FUN_0800dd3c` never calls it, and its
real caller is almost certainly the manual-drive dispatcher
(`FUN_0800d7ec`, which calls it unconditionally at its own top and shares
its `active` flag's RAM address with `manual_drive.h`'s `suppressed`
gate), not this return-to-dock orchestrator. It is kept in the codebase as
a correctly separate, confirmed-real module rather than force-fit into a
call site it doesn't actually belong to.

## VERIFIED and IMPLEMENTED: two automatic-mode sequencers

`FUN_0800c004` (5-phase: Entry, Searching, Cruising, Reversing, Pausing)
and `FUN_0800cdf4` (7-phase bump recovery) are real control algorithms with
decompiled tick thresholds and speed constants, implemented in
`reverse/arduino/SmartMowerBench/src/automatic_sequencer.{h,cpp}` and
`bump_sequencer.{h,cpp}` respectively, with host tests validating the exact
thresholds.

**Confirmed structure and constants**: phase transitions, tick counts
(500/600/35/20/180/500 for the first sequencer; 100/350/200 for the
second), and speeds (350 cruise, -150/500/400/300 ramp rates, -100 final
pivot steering).

**Not confirmed**:
- The physical meaning of `FUN_0800c004`'s two boundary-signal thresholds
  (`0x47e`/`0xb46`) — plausibly a two-coil boundary-wire detector, not
  established.
- The physical meaning of `FUN_0800cdf4`'s two "bump flag" bytes —
  plausibly left/right collision switches, not established.
- Where the compass heading `FUN_0800bf98` (used by the bump sequencer's
  rotation tracking) actually reads from. It is almost certainly the
  bit-banged two-wire protocol on PB6/PB7 (see below), but that protocol
  itself was not reverse-engineered — this project exposes a
  `heading_degrees` input instead of implementing the sensor driver.
- A "compass trim" subsystem (`FUN_08000f88`/`FUN_08001034`) was found
  writing a bounded 380-470 value into the exact same persistent "base"
  slot `FUN_0800bb74` uses — **but no confirmed consumer reads that value
  back as steering** in either sequencer (every traced `FUN_0800bae8` call
  is a literal `0` or `-100`, never a variable). This project does not
  implement it, to avoid asserting a connection that was not found.

## VERIFIED: call-graph reachability, from a raw instruction scan

Ghidra's own decompiled C text is not reliable for answering "is this
function actually called". For example, the keypad callback starts at
`0x0800614c` in the analysis image, not `0x08006144` as Ghidra inferred
from the unadjusted vector table. The callback compares an integer event
to values like `0xd`/`0xe`/`0x110`, not a pointer. Textually grepping for
`FUN_xxxxxxxx(` in the decompiled corpus is therefore not trustworthy for
proving a function is dead — and, as the correction above shows, **even a
raw-instruction `BL` scan only proves "nothing calls this with a direct
BL/B.W", not "this code never runs"**: large stretches of real code can be
entirely missing from the listing such a scan is built from.

Every Thumb-2 `BL`/`BLX` instruction in the full 124,928-byte image was
decoded directly from the raw bytes (standard `S`/`J1`/`J2`/`imm10`/`imm11`
encoding, PC = instruction address + 4) — 2,522 `BL` instructions, 374
unique targets — and, in the follow-up investigation above, unconditional
tail-call `B.W` branches were added too (50 more edges). This is the
strongest Ghidra-independent evidence this project has, but it is a floor
on reachability, not a ceiling: it can prove a function IS called
(a real `BL`/`B.W` targeting it exists), but "zero such instructions
found" only means "not called this way" — a register-indirect call
(`BLX Rn`), a jump through a function-pointer table, or code outside both
scans entirely (as `FUN_0800d7ec` etc. were, until forced disassembly
found them) can all still make a function live.

## VERIFIED: blade GPIO, bump-switch GPIO, and the top-level activity dispatcher

This section covers a single investigation prompted by the user's
explicit correction that physical hardware access is unnecessary —
"everything needed is in the firmware... we only need to match the
existing firmware, not design a new one." Every item below was resolved
purely from the firmware image, using the same forced-disassembly and
raw-literal-scan techniques as the corrections above, now applied
specifically to items this project had previously filed under "needs a
schematic/oscilloscope."

**Blade GPIO — the single biggest open item, now resolved.** A raw
whole-binary scan for the blade RAM flag's address (`0x2000029c`, the
target `FUN_0800bdc0` writes) found exactly one other reference to it, in
a function Ghidra's auto-analysis had collapsed into the tiny
`FUN_08010e0c`. Forcing that address range open found the function reads
the flag and calls the two register-level GPIO helpers (below) on
`0x40011400` (GPIOD base) with mask `8` (pin 3): flag `== 0` drives PD3
HIGH; flag `!= 0` starts a coast-down delay counter (`0x2000029e`) that
holds PD3 HIGH until it reaches zero, then drives it LOW. This is
implemented and tested as `blade_output.h/.cpp`, wired into
`SmartMowerBench.ino`.

**The three register-level GPIO helpers — the master key for every pin
found this session.** Every GPIO write/read in this firmware goes through
exactly three tiny functions:
  - `FUN_08001612(port_base, mask)`: `*(port_base+0x14) = mask` →
    GPIOx_BSRR (set). `digitalWrite(pin, HIGH)`-equivalent.
  - `FUN_08001616(port_base, mask)`: `*(port_base+0x10) = mask` →
    GPIOx_BRR (reset). `digitalWrite(pin, LOW)`-equivalent.
  - `FUN_08001600(port_base, mask)`: `(*(port_base+8) & mask) != 0` →
    GPIOx_IDR test. `digitalRead(pin)`-equivalent.
Any call site into these three, with its `port_base` argument resolved
against the STM32F103 peripheral table, directly gives a confirmed pin.

**The firmware's peripheral-init routine, `FUN_08002404`.** A raw scan
for the ADC1 base address (`0x40012400`) as a literal word found a single
reference inside another Ghidra auto-analysis blind spot (Ghidra had
collapsed the real ~4KB of code at `0x08001f04`–`0x08002984` into a tiny
stub). Forcing it open found this function: the firmware's hardware
bring-up routine, written in the unmistakable shape of the STM32F10x
Standard Peripheral Library (`GPIO_Init`/`ADC_RegularChannelConfig`/
`TIM_TimeBaseInit`/`DMA_Init` call patterns — pin masks, `GPIO_Speed_*`
values 1/2/3, and `GPIOMode_TypeDef` mode nibbles 0x00/0x04/0x10/0x48 all
match that library's real enum values exactly). Resolving every
literal-pool port/peripheral address it passes (by reading the 4-byte
word stored at each labeled address — the same "the label is a container,
not the value" pattern as every other `DAT_`/`_LAB_` symbol in this
corpus) gives a complete pin table:

| Port/pin(s)              | Mode                | Notes |
|---------------------------|--------------------|-------|
| PE5, PE6                   | Out_PP, 50MHz       | SPI2/keypad subsystem (see below): PE5 driven HIGH by `FUN_08001df4`, plausibly an enable/power line for the secondary keypad/display board; PE6 configured but left unset here |
| PD2                        | Out_PP, 50MHz       | status LED (`FUN_08001f04`, modulo-5 blink cadence) |
| PD8, PD9, PD10, PD12, PD13, PD14 | Input, pull-up (IPU), 10MHz | PD8/PD10/PD12 confirmed read directly by `FUN_08001ff0` (see below) |
| PE8, PE9, PE10, PE11       | Input, floating, 50MHz | bump-switch inputs — see below |
| PA1, PA2                   | Analog (AIN)        | ADC1 channel 1, 2 (rank 1, 2) |
| PC0, PC1, PC2, PC3         | Analog (AIN)        | ADC1 channel 10, 11, 12, 13 (rank 3-6) |
| PA3                        | Out_PP, 10MHz       | unidentified output |

ADC1 is configured for a continuous 6-channel scan (the 6 analog pins
above, in rank order), DMA'd (DMA1 Channel1) into RAM `0x20000958` (6x
`uint16`, same rank order: PA1, PA2, PC0, PC1, PC2, PC3). A *second* DMA
setup in the same function (DMA1 Channel3) uses **GPIOE_IDR**
(`0x40011808`) as its peripheral source address and `0x20000a30` as its
RAM destination, triggered by TIM1 — this is a hardware mechanism for
continuously snapshotting all of GPIOE's input pins into a RAM ring
buffer without CPU polling.

**Bump-switch GPIO — fully resolved and wired.** `0x20000a30` (the DMA
destination above) is the *exact* address `FUN_08001f30`'s own literal
pool resolves to (`_LAB_08001fec`) for its 100-sample debounce window —
confirming that function's majority-vote debounce (>7-of-100 samples)
operates on GPIOE pins 8/9/10/11 specifically. Its argument (the struct it
updates) was traced via `scan_bl_targets.py`, which found its *only*
caller sitting in yet another un-appended gap (see below); resolving that
caller's argument literal gives `0x200000c0` — the *exact* RAM address
`bump_sequencer.cpp` and `home_bump_recovery.cpp` already use for
`DAT_0800d0d8`/`DAT_0800ee40` (`bump_flag_a`/`bump_flag_b`). The mapping:
PE10 (>7/100) sets the byte to `2` (the value both sequencers actually
test for); PE9 sets it to `1` (never tested against, by either
sequencer); PE8 and PE11 do the mirror pair for the second byte
(`bump_flag_b`: PE8 → `2`, PE11 → `1`). Implemented as `bump_debounce.h`
(pure, host-tested logic) plus `bump_switch_input.h/.cpp` (Arduino GPIO
polling glue, substituting a software ring buffer for the DMA mechanism),
wired into `SmartMowerBench.ino` and both sequencers' inputs.

**The top-level activity dispatcher, `FUN_0800f224`.** `scan_bl_targets.py`
attributed `FUN_08001f30`'s only caller to `FUN_0800d0e4 (+0x2144)` — a
~8.5KB offset that is obviously wrong for a direct call, the same
"blind-spot" pattern as every other correction in this document. The
actual cause this time was different and worth recording: `FUN_0800d7ec`
(`ManualDrive`), `FUN_0800d9e8` (`HomeWireSequencer`), `FUN_0800dd3c`
(`DockApproach`), and `FUN_0800ea34` (`HomeBumpRecovery`) — all four
resolved and *implemented* in earlier sessions — were never actually
appended to `reverse/SmartMowerPlusV3.0.7.ghidra-c.txt`, so
`scan_bl_targets.py`'s function-boundary table (which reads that text
file) had no record of them, and treated the entire span from
`FUN_0800d0e4`'s true end to the next *text-file-documented* function
(`FUN_0800f4d8`) as one undifferentiated gap. Manually disassembling
around the reported call site (`arm-none-eabi-objdump -M force-thumb`,
since re-running Ghidra wasn't necessary for a function this short) found
a genuine, previously-unknown function at `0x0800f224` — the real
top-level dispatcher that reads a 3-bit activity/status code and drives
every sequencer this project has already implemented. **Re-verified
against a real Ghidra decompile** (re-running headless analysis
specifically for this reassessment — see the correction below for why
that mattered):

- status `== 2` → `Activity::Returning`: plain ramp-apply while an outer
  counter runs; once it expires, calls `FUN_0800dd3c` (`DockApproach`)
  **then** `FUN_0800bdc0(1)` (disables the blade) **then** the motor-apply
  call. Confirms Y7/Returning disables the blade (already implemented),
  and — new information — that `DockApproach` may be called only once per
  counter expiry in the real firmware, not every tick as this project's
  `tick_return_to_dock` does; the counter's rate was not identified.
- status `== 3` → `Activity::Manual`: calls `FUN_0800d7ec` (`ManualDrive`)
  directly. Matches this project's existing dispatcher and the
  already-confirmed "Y8 only accepted while status reads 3" fact.
- status `== 4` → `Activity::Automatic`: once its own counter expires,
  calls `FUN_0800c004` (`AutomaticSequencer`) **then** `FUN_0800bdc0(0)`
  (**enables** the blade). This was a genuine gap: this project's `Y5`
  handler did not set `blade_on = true`. Now fixed in `mower_state.cpp`
  and covered by a new `mower_state_test.cpp` case. **Re-verified**: the
  Ghidra re-decompile matches this exactly, so this fix stands.
- status `== 0`/`1`/`5` all enable the blade (`FUN_0800bdc0(0)`) on their
  "normal" path and do a plain ramp-apply with no sequencer call; `1`
  additionally has a conditional path (no `bdc0` call, just
  `FUN_0800c544`+the motor-apply call) when a counter/flag condition
  trips. None of these three unconditionally *disables* the blade, so
  none of them cleanly maps to `Activity::Idle` the way `2`/`3`/`4` map
  to `Returning`/`Manual`/`Automatic` — they may be internal sub-states
  (e.g. a transient boot default, a paused-but-still-"live" state, or
  something this project's simpler 4-activity model doesn't distinguish)
  rather than one of them being Idle. This project does not guess further.
- `FUN_0800d0e4` (the bump-debounce value-accounting function, already in
  this corpus) is called on every status value except `3`.

**Correction (caught on reassessment with a stronger model, by re-running
Ghidra instead of trusting the earlier manual transcription alone)**: an
earlier revision of this section claimed status `== 5` "looks like
`Activity::Idle`/stop: unconditionally calls `FUN_0800bdc0(1)` (disables
the blade)". That was wrong — re-disassembling the exact call site shows
`movs r0, #0` immediately before the `bl 0x800bdc0`, with nothing in
between that touches `r0`, so the real call is `FUN_0800bdc0(0)`
(**enables** the blade), not `(1)`. A real Ghidra decompile of the same
function (re-run specifically to check this) independently confirms it:
`func_0x0800bdc0();` with no visible argument for that one call site
(Ghidra's own parameter-count inference faltering, consistent with 0 —
every other call in the same function that genuinely passes `1` or `0`
renders with that literal visible). This error did not affect any actual
code change — this project's Y0/Y6/Y7-release-the-blade behavior in
`mower_state.cpp` was justified from a separate, independently-confirmed
source (`FUN_0800a630`'s Y-command dispatch), not from this claim — but
the documentation itself was wrong and is corrected above. This is a
useful reminder that a manual disassembly transcription, however
carefully double-checked by eye, is not as reliable as an actual
decompile when one is available; re-running Ghidra for every
manually-transcribed function in this corpus would be worth doing before
trusting any of them further.

The full transcription (manual, from raw disassembly, not Ghidra output)
is appended to `reverse/SmartMowerPlusV3.0.7.ghidra-c.txt`. Several of its
fields remain unidentified (the two outer counters' reset values/rates,
`FUN_0800c544`, `FUN_0800b8d8`, and the shared tail's own distance/alarm
check) — see "Safe next evidence" below.

**The boundary-signal processing chain — now fully closed, and re-verified
with a real Ghidra decompile this session.** The "one more hop" flagged
just above was the very next thing traced: resolving `FUN_08001034`'s
callees the same way (via `scan_bl_targets.py`) found `FUN_08001088`
(the same blind-spot pattern, confirmed by re-importing the firmware
completely fresh and finding Ghidra's default auto-analysis creates no
function at that address at all), which calls a 16-sample rolling-
average routine (`FUN_08000d20`) once per ADC1 scan-rank channel and
writes each result directly into `0x2000094c` (the exact struct
`boundary_signal_a`/`b` read) at fixed offsets. `boundary_signal_a`
(offset `+6`) is channel 0 = **PA1**; `boundary_signal_b` (offset `+8`)
is channel 4 = **PC2**. The averaging buffer size (96 halfwords = 16
scans x 6 channels) independently confirms the DMA `BufferSize` field
decoded from `FUN_08002404` earlier in this section. **Re-verified**:
re-decompiling `FUN_08001088` with Ghidra (not just the manually-
transcribed disassembly used when this was first found) shows the exact
same six channel-to-offset mappings, confirming both PA1 and PC2 stand.
Implemented as `boundary_filter.h/.cpp` (pure averaging logic,
host-tested) and `boundary_wire_input.h/.cpp` (Arduino `analogRead()`
glue), wired into `SmartMowerBench.ino` and `automatic_sequencer.cpp`'s
inputs.

**Practical upshot, reinforcing the correction above twice over:** three
more "needs a schematic/oscilloscope" items (the blade output, the
bump-switch inputs, and the boundary-wire ADC channels) and one "no
callers found" result (the activity dispatcher) all resolved entirely
through firmware analysis, exactly as the user predicted. The recurring
cause of every false "unconfirmed" or "no caller" claim in this project
has been incomplete bookkeeping — either Ghidra's auto-analysis
genuinely missing code, or this project's own corpus file lagging
behind work already done in Arduino source — not information genuinely
absent from the binary.

## VERIFIED: compass, wireless UART, SPI2/SPI3, and the master setup/loop

A direct follow-up to the previous section, prompted by the user asking
for "all of them" against the remaining unresolved-items list. Found via
the same techniques (raw literal scans, `scan_bl_targets.py`, and manual
disassembly for functions Ghidra's auto-analysis never discovers —
re-confirmed on reassessment, see the correction below, to be the same
blind-spot pattern as everywhere else in this document, not a distinct
failure mode).

**Compass/heading — pins confirmed, protocol not reverse-engineered.**
`FUN_0800ff40` configures **GPIOB pins 6 and 7 as open-drain outputs**
(`Out_OD`), the unambiguous I2C bit-bang signature (open-drain is
required for a wired-AND bus) — confirming **PB6 = SCL-equivalent, PB7 =
SDA-equivalent**. The same function also writes `AFIO_MAPR`'s `SWJ_CFG`
bits to select SW-DP-only debug mode, freeing PA15/PB3/PB4 from their
default JTAG function — independent corroboration of the SPI3 finding
below, since SPI3 needs exactly those three pins. The actual I2C-style
register protocol (device address, register map, start/stop timing) was
not reverse-engineered; `heading_degrees` remains a named input rather
than a real driver.

**Wireless UART — fully resolved: USART3, not USART1.** This project's
earlier note that USART2/USART3 "have distinct real interrupt handlers"
came from reading this firmware's flash-resident vector table directly —
which turned out to be unreliable here: disassembling the USART2/USART3
vector addresses found incoherent, highly repetitive non-code bytes (a
lookup table, not a handler), and checking the full vector table found
the USART1 slot pointing to the same handler address repeated 39 times
(a generic default/unused-interrupt stub) — all consistent with this
firmware not using its flash vector table for every peripheral, or with
stale/padding data at those specific table slots. The reliable evidence
came from the firmware's own initialization code instead: `FUN_08011718`
configures **GPIOB pin 11 as a floating input (RX) and pin 10 as AF_PP
(TX)** — confirming **USART3: PB10 = TX, PB11 = RX** (the standard,
unremapped pinout) — then pulses **GPIOE pin 15** HIGH then LOW with a
long delay (a reset/enable pulse for the external wireless module), then
initializes USART3 with baud literal `0x1c200` = **115200 decimal**,
exactly matching this project's already-confirmed protocol baud rate.
`scan_bl_targets.py` traced `FUN_08011718`'s only caller to the
firmware's real `main()`-equivalent (see below), confirming it runs once
at boot, not repeatedly.
**Fixed in code**: `SmartMowerBench.ino` previously called the
unqualified `Serial` object, which STM32duino's "Generic F103VCTx" board
variant maps to USART1 (PA9/PA10) by default — the wrong peripheral. It
now uses `Serial3` (STM32duino's fixed-pin USART3 object), matching this
confirmed finding.

variant maps to USART1 (PA9/PA10) by default — the wrong peripheral. It
now uses `Serial3` (STM32duino's fixed-pin USART3 object), matching this
confirmed finding.

**SPI2 — the local button/keypad interface, not a mystery ADC ladder.**
**Correction, caught on reassessment**: an earlier revision of this
section attributed the SPI2 GPIO configuration to `FUN_08001cf8`. A
fresh Ghidra decompile shows `FUN_08001cf8` only sets **GPIOB pin 12**
HIGH (a bare register poke, not a `GPIO_Init` call — it assumes the pin
is already configured) and re-triggers two adjacent DMA1 channels
against SPI2's data register (`0x4000380c`) with memory destinations
`0x20000496` and `0x2000089b` — i.e. it *requests the next transfer*,
not a one-time init, matching its "called every third tick" behavior
below. The actual GPIO + SPI2 peripheral `GPIO_Init`/`SPI_Init`/
`SPI_Cmd` configuration is a *different* function, `FUN_08001df4`
(called once from the master setup function, alongside `FUN_08001cf8`'s
sibling caller) — **full SPI2 pinout now confirmed**: GPIOB pins 13/14/15
as `AF_PP` (**SCK = PB13, MISO = PB14, MOSI = PB15**) and pin 12 as
`Out_PP`, immediately driven LOW (**NSS = PB12**, confirming the prior
finding), against SPI2 base `0x40003800`. The same function also writes
an initial 4-byte pattern (`0x59 0x47 0x4b 0x4a`) into `0x20000496` (the
*exact* button-reader mailbox `FUN_08001a38` — this project's already-
confirmed-live button-code reader — reads) and clears its `+0x405`
companion byte, i.e. seeds the mailbox to a safe default before any real
SPI2 data arrives. **Bonus resolution**: the same function configures
**GPIOE pins 5 and 6** as `Out_PP` (previously listed in this document's
pin table as "unidentified outputs") and immediately drives **PE5 HIGH**
— almost certainly an enable/power line for whatever secondary
keypad/display board is on the other end of this SPI2 link, with PE6
left configured but unset (possibly driven elsewhere, or reserved).
Together this proves the local keypad is read over **SPI2** (NSS=PB12,
SCK=PB13, MISO=PB14, MOSI=PB15) with DMA, not a resistor-ladder ADC pin
or a direct GPIO matrix scan as this project previously speculated.

**SPI3 — fully resolved.** `FUN_0801082c` (already a genuine Ghidra
decompile in the corpus, just not previously read closely for its GPIO
arguments) configures **GPIOB pins 3/4/5 as AF_PP** — **PB3 = SCK, PB4 =
MISO, PB5 = MOSI** — and **GPIOA pin 15 as Out_PP**, immediately driven
LOW — matching this project's prior "CS = PA15" finding exactly, now
with the data/clock pins confirmed too. It also configures **GPIOD pin
11 as input pull-up**, plausibly a data-ready/busy line from whatever
chip is on the other end. `FUN_08010346` (also already in the corpus),
called immediately after SPI3 init in the master setup sequence, checks
an external chip for a `0xa5a5` magic-number marker and takes a
different path if absent — strong supporting evidence for this project's
existing "external SPI EEPROM/flash for area/schedule storage" inference,
now with every pin confirmed.

**The master `setup()`+`loop()` function, `FUN_08013354`.** Found via
`scan_bl_targets.py` reporting `FUN_08011718`'s only caller inside
`FUN_08013304` — a case of the *same* auto-analysis blind spot
documented throughout this project, not a new failure mode: Ghidra's
default analysis never creates a function at `0x08013354` at all (a
freshly re-run, completely untouched import confirms this), so every
address in its body gets attributed to whatever named function happens
to precede it — here, `FUN_08013304`, a genuinely complete, correctly-
bounded, unrelated 15-line comparison helper, still correctly documented
elsewhere in this corpus for its own real, short body. **Correction,
caught on reassessment**: an earlier revision of this document called
this "Ghidra's own decompiler truncating a function's printed output
short of its real byte range" and treated it as a third, distinct
failure mode alongside genuine auto-analysis blind spots and this
project's own lagging corpus file. Re-verifying with a fresh Ghidra
import (not just the manually-transcribed disassembly used originally)
shows that characterization was wrong: there is no decompiler
truncation here or anywhere else this correction applies (see also the
boundary-signal-chain correction below) — it is the *same* blind-spot
pattern as every other correction in this document, just not yet
force-disassembled at the time it was first encountered. This function
calls, once, in order:
`FUN_0800fcb0`, `FUN_08001df4` (SPI2/button-system setup),
`FUN_0800b8e4` (confirmed TIM4 motor-PWM setup), `FUN_0800ff40`
(compass/PB6-PB7, above), `FUN_0801082c` (SPI3, above), `FUN_08010346`
(external-flash presence check), `FUN_08011718` (USART3/wireless,
above), `FUN_08002404` (confirmed GPIO/ADC1/TIM1,3,5,6 init, prior
section), `FUN_0800f49c` and `FUN_080073b0` (RAM/state-variable
initialization). It then loops forever calling `FUN_0800d220` (the real
main dispatcher, below), a conditional function-pointer callback,
`FUN_080067c0` (schedule/area-matching and automatic blade-start logic —
not GPIO-related, not traced further), and `FUN_08001c92` (this
project's already-confirmed UTF-8 LCD string decoder) with a fixed
message — the strongest evidence yet that the LCD-rendering system
(previously retracted from "confirmed dead," see the correction above)
really does run every loop iteration.

**The real main dispatcher, `FUN_0800d220`, and a correction to
`trigger_a`/`trigger_b`.** This function was already cited elsewhere in
this corpus as `FUN_08001a38`'s caller; its full body was traced this
session, then independently re-verified with a fresh Ghidra decompile on
reassessment. It round-robins (mod 3) between calling `FUN_0800f75c`
(count 0, not traced), `FUN_08001cf8` + `FUN_08001ff0` together (count
1), and `FUN_08001a38` (count 2, the button reader) — **correction,
caught on reassessment**: an earlier revision of this section said the
button reader is called "always", which overstated it; the Ghidra
re-decompile shows it is the third branch of the *same* round-robin, so
it only runs on every third call like the other two, not every call.
Separately (gated by its own flag, not the round-robin counter) it also
checks the shared activity-status byte at RAM `0x20000360` — the *same*
struct base `FUN_0800f224` (the *other* top-level dispatcher, previous
section) also uses, confirming both dispatchers share one central state
block.
**Critical finding**: `FUN_08001ff0`'s packed return byte is stored at
RAM `0x200000bf` — which this project had *already*, independently,
resolved from four different source files
(`bump_sequencer.h`'s `DAT_0800d0bc`, `home_bump_recovery.h`'s
`DAT_0800ee3c`, `home_wire_sequencer.h`'s `DAT_0800dd1c`, and
`dock_approach.h`'s `DAT_0800e168`) as the shared `trigger_a`/`trigger_b`
byte. This is now proven to be **not raw bump switches**: bits 0 and 1
are always set or cleared *together* by `FUN_08001ff0`, driven by either
a heading-drift counter exceeding 400 ticks (while the activity-status
byte reads 1 or 2) or a boundary-threshold comparison dropping below half
the summed boundary-signal average — a composite heading/boundary-wire
anomaly signal, not two independent switch inputs. The same function
separately writes bits 2/4/5/6 of that byte from direct reads of GPIOD
pins 8, 10, and 12 (confirmed `IPU`/pull-up inputs per `FUN_08002404`'s
pin table) — no reader of those specific bits was found this session,
so this project does not claim what they do. All four header comments
(`bump_sequencer.h`, `home_bump_recovery.h`, `home_wire_sequencer.h`,
`dock_approach.h`) have been updated to cite this; no sequencer logic
changed, since the existing boolean `trigger_a`/`trigger_b` model was
already correct about the RAM byte's bit layout, just not its ultimate
source.

**What this leaves genuinely unresolved**, after reasonable effort: the
6 dock-approach `zone_thresholds` — `FUN_0800dd3c` was never appended to
this corpus (see the prior section), and its struct base
(`DAT_0800e15c` → RAM `0x20000360`) turned out to be the same ~107-
reference central state block `FUN_0800f224`/`FUN_0800d220` also use,
making a pure literal-address scan impractical for isolating just the
zone-threshold writer among dozens of legitimate unrelated touches. The
exact I2C-style compass protocol remains open for the same reason:
further progress needs either substantially more time tracing the shared
struct's individual field writers, or genuinely new evidence this
project doesn't have reason to expect purely from more literal-address
scanning.

## VERIFIED: the blade's coast-down delay (500 ticks), and PC0 as a likely blade sensor

A direct follow-up resolving one of the two items left most clearly
actionable above. `FUN_0800b8d8` (already a genuine Ghidra decompile in
the corpus) is a one-line helper: `*DAT_0800b8e0 = param_1`.
`DAT_0800b8e0` resolves to **RAM `0x2000029e`** — the *exact* address
`blade_output.h` already documents as the blade's coast-down delay
counter (the field right after the blade on/off flag at `0x2000029c`).
`scan_bl_targets.py` found 4 real callers (3 of them mis-attributed by
its text-corpus-based function table to `FUN_0800d0e4`, the familiar
"never-appended-to-corpus" gap pattern — one was manually confirmed to
sit inside `FUN_0800dd3c`/`dock_approach.cpp` by its neighboring
`DAT_0800e144`/`DAT_0800e15c` references, both already-documented
`dock_approach` fields):
- **Inside `FUN_0800dd3c` (dock_approach), at the exact point it sets
  `docked = true`**: passes the literal **500**.
- Inside `FUN_0800f224` (the top-level activity dispatcher's shared
  tail, already transcribed above): passes **500**, gated by a 30-tick
  sustained-condition counter whose own gating flag is written by...
- `FUN_0800f62c` (already a genuine Ghidra decompile in the corpus,
  previously read only for its PD2 LED-blink logic): reads
  **`0x2000094c+4`** (the boundary-signal struct's channel-2 slot — ADC1
  channel 10, **PC0**) and applies a 200/115 hysteresis threshold,
  writing a debounced "signal present" flag (`0x2000002f`) that
  `FUN_0800f224`'s 30-tick counter above gates on.
- A 4th call site (location not further identified) passes **800**
  instead, for a condition this project did not trace.

**Confirmed**: 500 ticks is the real coast-down delay at dock arrival
specifically. **Plausible, not confirmed**: PC0 (ADC1 channel 10) is a
blade-related sensor (current sense or stall/back-EMF detection) given
its direct causal link to the blade's own coast-down counter — but this
project does not know PC0's exact physical meaning, only this one
confirmed consumer.

**Implemented (corrected on reassessment — see below)**: `SmartMowerBench.ino`
applies the confirmed 500-tick coast-down whenever `DockApproach::step()`
signals `blade_stop_requested` (every tick it processes
`DockApproachPhase::Entry`), and keeps an immediate stop (0) for every
other blade-off transition. An earlier revision of this wiring applied
the coast-down at `DockApproachEvent::Arrived` instead — see the
reassessment section below for why that was wrong and how it was fixed.

## VERIFIED (and one bug fixed): reassessing this session's own work with a fresh Ghidra decompile

Re-running Ghidra fresh for every function this session relied on manual
Thumb-2 disassembly transcriptions for, rather than trusting those
transcriptions at face value — prompted directly by a request to
reassess this session's findings with more scrutiny. Most held up
exactly; two did not, one of which was a real bug in shipped behavior,
not just documentation.

**Confirmed correct, unchanged**: `FUN_0800f224`'s status `==2`/`3`/`4`
branches (Returning/Manual/Automatic, including the Y5-enables-blade
fix), the shared tail's PC0-threshold-gated `FUN_0800b8d8(500)` call,
`FUN_08011718` (USART3 pins/baud), and `FUN_08001088`'s six channel-to-
offset mappings (confirming PA1/PC2) all decompile identically to what
this project already had.

**Error #1, documentation only, no code affected**: `FUN_0800f224`'s
status `== 5` branch was documented as "unconditionally calls
`FUN_0800bdc0(1)` (disables the blade)". Re-disassembling the exact call
site shows `movs r0, #0` immediately before the `bl` with nothing in
between touching `r0` — the real call is `FUN_0800bdc0(0)` (**enables**
the blade). A fresh Ghidra decompile independently confirms it (that one
call renders with no visible argument, consistent with 0, while every
other call in the same function that genuinely passes 1 renders with `1`
visible). This did not affect any code: this project's Y0/Y6/Y7-release-
the-blade behavior was justified from a separate, independently-
confirmed source (`FUN_0800a630`), not from this claim. Corrected above
(see the status-dispatcher bullet list) — this project no longer asserts
any of status `0`/`1`/`5` maps to `Activity::Idle`.

**Error #2, real code, now fixed**: the 500-tick blade coast-down was
wired to the wrong event, compounded by an independent bug in
`blade_output_apply` itself.
- *Wrong event*: `FUN_0800b8d8(500)` was believed to sit at
  `FUN_0800dd3c`'s `docked = true` point (`DockApproachEvent::Arrived`).
  Getting a full Ghidra re-decompile of `FUN_0800dd3c` (never previously
  appended to this corpus, see the earlier section) shows the real
  `FUN_0800b8d8(500)`+`FUN_0800bdc0(1)` pair sits at the *top* of
  `DockApproachPhase::Entry` instead — run on *every* tick that phase
  stays Entry (including repeated `StillApproaching` ticks), not once.
  `Arrived` does have its own `FUN_0800bdc0(1)` call, confirmed via the
  same re-decompile, but with no accompanying `FUN_0800b8d8` call at all
  — it relies on whatever the counter already decremented to since Entry
  last ran. Fixed: `DockApproach::step()` gained a `blade_stop_requested`
  out-param (mirroring `AutomaticSequencer`'s existing `notify_code`
  out-param convention) set at Entry; `tick_return_to_dock` threads it
  through; `SmartMowerBench.ino` now re-arms the coast-down every tick
  it's true, and only sets `state.blade_on = false` (no fresh coast-down)
  at `Arrived`, matching the real firmware's own asymmetry.
- *Independent bug*: `blade_output_apply` set the coast-down counter AND
  drove the pin LOW in the *same* call whenever the countdown was at its
  resting value of 0 — meaning the very first "stop" call cut the blade
  immediately regardless of `stop_delay_ticks`, never actually coasting,
  irrespective of which event it was wired to. This module has no host
  test (consistent with this project's other hardware-only modules), so
  nothing caught it automatically; fixed by making a nonzero
  `stop_delay_ticks` (re-)arm the countdown without an immediate cutoff,
  and 0 mean "leave the existing countdown alone" (needed so repeated
  calls with the same nonzero value keep re-arming without ever
  auto-cutting early) — see `blade_output.h`'s updated comment for the
  exact semantics and a new `dock_approach_test.cpp` case covering the
  "stays true across repeated Entry ticks" behavior this bug class could
  recur in.

**Error #3, phrasing only, no conclusions affected**: this document
twice described a function (`FUN_08001088`, and separately the master
`setup()`+`loop()` function `FUN_08013354`) as hidden inside "Ghidra's
own decompiler truncating a function's printed output short of its real
byte range" — framing it as a third, distinct failure mode alongside
genuine auto-analysis blind spots and this project's lagging corpus
file. Re-importing the firmware completely fresh (no prior manual
intervention) and checking confirms there is no such function at either
address at all in a default analysis — it is the *same* blind-spot
pattern as everywhere else in this document, just encountered via a
different discovery path (`scan_bl_targets.py` attributing a call to the
nearest *named* function rather than reporting "no function here").
Corrected in both places above; no conclusion drawn from either finding
changes.

**Methodology note for future sessions**: a manual Thumb-2 disassembly
transcription, however carefully double-checked by eye against the raw
bytes, is measurably less reliable than an actual Ghidra decompile once
one is available — both real errors found this pass came from trusting
a manual transcription's own reasoning (about which register held which
value, or about why a function wasn't where expected) rather than
feeding the question back through Ghidra. Where re-running Ghidra for a
specific function is feasible (it was, every time it was tried this
session — see the commands below), prefer it over extending a prior
manual transcription further.

## What is still unknown

- which physical side (left/right) Motor A vs Motor B drives
- the physical meaning of PA2/PC1/PC3 (ADC1 channels 2/11/13) — readers
  are confirmed (`DAT_080010e4+10`/`+0`/`+2` respectively; see the
  `FUN_08001088` entry in `reverse/SmartMowerPlusV3.0.7.ghidra-c.txt`),
  purposes are not. PC0 (channel 10) is now a plausible, not confirmed,
  blade sensor — see above.
- the exact I2C-style compass register protocol on PB6 (SCL)/PB7 (SDA) —
  pins are confirmed (see above), but device address, register map, and
  bit timing were not reverse-engineered
- the 6 dock-approach zone-classification thresholds' physical sensors,
  and `dock_approach.h`'s `bump_status_a`/`bump_status_b` fields' RAM
  address (confirmed to be a *different* byte from the bump-switch
  debounce struct, per that function's own distinct "==1"/"==2"
  comparisons) — genuinely hard to isolate further: the struct base sits
  inside a ~107-reference shared block both top-level dispatchers also
  use, so a literal-address scan can't isolate just this writer; it
  needs `FUN_0800dd3c` re-decompiled and appended to the corpus, not
  another scan (see "Safe next evidence" below)
- bits 2/4/5/6 of the `trigger_a`/`trigger_b` byte (RAM `0x200000bf`),
  written by `FUN_08001ff0` from direct GPIOD 8/10/12 reads but with no
  confirmed reader found this session
- the local button/LCD menu system: `FUN_08001a38` (button-code reader)
  is confirmed live, called from `FUN_0800d220`, and its input mailbox
  (SRAM `0x20000496`) is now confirmed filled via SPI2 + DMA (NSS = PB12;
  see above) — not a resistor-ladder keypad or a secondary GPIO scan as
  previously speculated. What remains open is the keypad side's own
  protocol over that SPI link (a secondary microcontroller or
  shift-register board is the likely far end, not directly confirmed).
  The E1750 panel observed on the mower has `A`, a green repeat icon,
  and a home icon. The [E1750 product listing](https://outl1.se/robotgrasklippare-lyfco-modell-e1750)
  identifies the three panel functions as start mowing, stop, and return
  to the charger. By their markings, green repeat is likely start, home
  is return, and `A` is likely stop by elimination. This is not a
  verified mapping to the firmware codes: the reader checks that the
  two nibbles of the mailbox byte are complements and can emit five
  distinct nonzero codes (`0x6`, `0x7`, `0xC`, `0xD`, `0xE`) depending
  on the input and state.

  **Trace to operation:** `FUN_08001a38` reads the SPI2 RX byte at
  `0x2000089b`, checks the inverted high nibble and debounces the low
  nibble (three repeat observations after the first sample). At
  `0x0800d26a`, `FUN_0800d220` calls it and stores the result as a halfword
  at `0x2000003a`. The main loop at `0x08013388` passes any nonzero event
  to the active UI table's second entry, calls the current table's first
  entry to render, and clears the event. The handler can switch tables
  before that render. The slot is shared: the periodic event `0x110`
  and some wireless paths also write it, so a handler seeing a value
  does not by itself prove a physical key produced it.

  The table selector is at `0x20000268`. Decoding the startup RAM data
  (scatter record at `0x0801e218`, decompressor at `0x08000c82`)
  supplies the callback pointers: strip the Thumb bit and subtract
  `0x6000` to get addresses in this analysis image. The raw instruction
  branches confirm these examples:

  | Active UI table | Event | Operation in that context |
  | --- | --- | --- |
  | `0x20000248` (`0x08006ea0`) or `0x20000158` (`0x080053a8`) | `0xD` | With the relevant UI selection and enable bit set, calls `FUN_0800f528(2)`. The later activity dispatcher runs `FUN_0800dd3c` (return to dock) when its interlocks permit. |
  | `0x20000148` (`0x080056fc`) | `0xD` | With its enable bit set and no pending menu selection, selects activity 1, not activity 4 (automatic mowing). |
  | `0x20000240` (`0x0800614c`) | `0x7`, `0xD`, or `0xE` | Same acknowledgement path for all three: clears the fault/status field and normally selects activity 0. A separate branch preserves activity when its condition is met. This is not a dedicated physical Stop binding. |
  | Boot table `0x20000120` (`0x0800a3fc`) | `0x6` or `0xC` | Changes UI table; neither branch starts mowing or returns to dock. |

  `0x7`, `0xD`, and `0xE` each clear one bit from `0xF`. `0x6` equals
  `0x7 & 0xE` and `0xC` equals `0xD & 0xE`, consistent with two-button
  combinations, but not proof of what the panel transmits. The trace
  proves a keypad-confirm path to return-to-dock, not a fixed `Home =
  0xD` mapping. A labeled capture of the RX byte for each physical
  button is still needed to tie the panel markings to the codes.

  The LCD-rendering side of the same system (`FUN_0800916c` and ~26
  callers) was previously asserted dead based on an incomplete
  call-graph scan — the master setup/loop function confirms it really is
  called every loop iteration (via `FUN_08001c92`'s UTF-8 decoder), so
  that prior "dead code" claim is now retracted with confidence, not
  just hedged.
- boot pins and option bytes
- the real tick rate/decimation of the top-level activity dispatcher's
  outer counters (`FUN_0800f224`) — in particular how often it actually
  calls `FUN_0800dd3c`/DockApproach relative to its own simple
  ramp-apply path, which this project's `tick_return_to_dock` does not
  reproduce (it calls `DockApproach::step` every tick)

## Safe next evidence

1. Board schematic or netlist
2. Reverse-engineering the PB6 (SCL)/PB7 (SDA) bit-banged I2C-style
   protocol (device address, register map, timing) to implement the
   compass heading read for real. **Correction**: an earlier revision of
   this document named `FUN_080006d2` as the likely protocol-read
   function; that was wrong — `FUN_080006d2` is a software
   float-to-integer cast helper (IEEE-754 exponent/mantissa extraction,
   part of the compiler's runtime library), unrelated to any sensor. The
   actual PB6/PB7 GPIO configuration is `FUN_0800ff40` (see above); the
   function(s) that actually clock data over that bus were not
   identified this session.
3. Resolving the 6 dock-approach zone-classification thresholds'
   physical sensors (`DockApproachInputs::zone_thresholds`) — the one
   piece of the now-fully-implemented return-to-dock orchestrator
   (`FUN_0800d9e8`/`FUN_0800dd3c`/`FUN_0800ea34`) that stays a named,
   unwired input rather than a located GPIO/ADC channel. Re-run Ghidra on
   `FUN_0800dd3c` and append it to the decompiled corpus (it was
   implemented in Arduino code and documented here, but — like
   `FUN_0800d7ec`/`FUN_0800d9e8`/`FUN_0800ea34` — never actually appended
   to `reverse/SmartMowerPlusV3.0.7.ghidra-c.txt`). Its struct base
   (RAM `0x20000360`) is shared by ~107 other functions across the whole
   firmware (confirmed the same base `FUN_0800f224` and `FUN_0800d220`
   use for their own activity-status byte), so a pure literal-address
   scan cannot isolate the zone-threshold writer the way it worked for
   every other item in this document — this one genuinely needs the
   decompiled text back, not just another raw scan.
4. Tracing the top-level activity dispatchers' remaining unidentified
   fields (`FUN_0800f224`'s status/counter struct fields at offsets
   8/0x26, the `DAT_0800f414`/`_0800f420`/`_0800f424`/`_0800f428`
   addresses, `FUN_0800c544`/`FUN_0800b8d8`, and `FUN_0800d220`'s own
   `FUN_0800f75c` tick-0 call and conditional function-pointer callback)
   to pin down the exact per-activity tick decimation.
5. PA2/PC1/PC3's purposes (`FUN_08001088` writes them to `0x2000094c`
   offsets `+10`/`+0`/`+2`, but nothing was traced reading them back
   out) — candidates include motor current sense and battery voltage.
   PC0 (offset `+4`) is no longer in this category — it has one
   confirmed consumer tied to the blade's coast-down timer, see above.
6. Physical confirmation on de-energized hardware: continuity from the
   identified MCU pins to the motor driver and connectors
