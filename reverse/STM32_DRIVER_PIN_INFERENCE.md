# STM32 motor-driver and pin inference

This file classifies firmware evidence only. It does not claim exact MCU pins
or a validated schematic.

## Strong evidence

The `.AES` candidate contains:

- a Cortex-M vector table at file offset `0x400`
- initial SP `0x20000f60`
- reset vector `0x08006144`
- Thumb instructions and STM32 peripheral constants
- GPIO-like register mask set/clear functions
- UART/SPI/I2C-like peripheral setup
- ADC/clock/sensor and motor-control state code

## Peripheral setup evidence

`FUN_08011718`:

- calls `FUN_08010030(1)` and other GPIO mask helpers
- sets GPIO masks `0x800`, `0x400`, and `0x8000`
- initializes a peripheral structure with a clock-like `0x1c200`
- writes `0x525` and `0x1c200` into a peripheral structure
- writes bytes `0x27, 0x02, 0x00, 0x01` into a peripheral configuration

This is evidence of:

- clock/RCC configuration
- GPIO mask setup
- a peripheral communication setup
- likely one UART/SPI/CAN/ADC peripheral, but exact bus is not yet proven

`FUN_08011634`:

- writes masks into peripheral `CR/CFGR`-like offsets `+0x0c`, `+0x10`,
  `+0x14`
- calls `FUN_08010090`
- computes a baud/divider-like value

This function strongly resembles STM32 serial-clock/peripheral configuration,
but Ghidra decompilation cannot prove the exact peripheral instance.

`FUN_080109f4`:

```text
register/index = param_1
value = param_2
action = peripheral write
```

It performs repeated 16-bit register writes and is called dozens of times by
`FUN_0801044c`, `FUN_08010774`, and `FUN_08010924`.

The repeated register writes are the strongest evidence for an external motor
controller or sensor device over SPI-like communications. Exact pin/CS/SCK/MOSI
assignments require a memory map or schematics.

## GPIO inference

These functions directly set or clear 32-bit masks:

| Address | Function | Inferred role |
| --- | --- | --- |
| `0x08010010` | Bunch 1 | GPIO/peripheral output mask |
| `0x08010030` | Bunch 2 | GPIO/peripheral output mask |
| `0x08010050` | Bunch 3 | GPIO/peripheral output mask |

Confidence:

- GPIO/peripheral register manipulation: **high**
- Three separate GPIO/peripheral banks: **medium**
- Exact port letters (A/B/C/D): **unknown**
- Exact physical pin numbers: **unknown**
- H-bridge enable/direction mapping: **unknown**

## Motor/drive inference

The firmware contains state machines for direction and schedule values,
especially in:

- `0x080029f4`
- `0x080034a0`
- `0x08007530`
- `0x080076fc`
- `0x08007acc`

Those functions edit state fields and call:

- memory clear
- state flag writes
- SPI/register write helper
- motor/sensor state subroutines

Likely firmware-side groups:

| Group | Evidence | Confidence |
| --- | --- | --- |
| Left/right wheel control | Separate 12-byte schedule/area fields and direction dispatch | medium |
| Blade control | Knife/blade command `Y8` in APK, separate state branch | medium |
| Ultrasonic sensor | F configuration field and initialization state | medium |
| Rain sensor | F configuration field and initialization state | medium |
| Touch/pressure sensor | F configuration fields and alarm state | medium |
| Compass | F configuration field | medium |
| Audible alarm | F configuration field | medium |

## Direct manual-drive pseudo-code

The Ghidra pseudo-C exposes signed left/right drive values directly:

### Left wheel

Address `0x0800bae8`:

```cpp
left_motor = 0;
left_motor = base_speed + requested_direction;
clamp(left_motor, -650, +650);

right_motor = base_speed - requested_direction;
clamp(right_motor, -650, +650);
```

The decompiled clamp constants correspond to `0x28a = 650` and
`-0x28a = -650`.

### Right wheel

Address `0x0800bb74`:

```cpp
right_motor = requested_direction;
right_motor = base_speed + direction;
clamp(right_motor, -650, +650);

left_motor = base_speed - direction;
clamp(left_motor, -650, +650);
```

This is a differential steering implementation:

- forward/reverse changes both wheel targets with the same sign
- left/right changes the wheel targets in opposite directions
- stop/state changes call these same helpers with a neutral direction

### Recursive control chain

The recursive Ghidra call graph establishes this path:

```text
reset_handler_08006144
  -> state_marker_write_0xe1
  -> memory_clear_1024_bytes
  -> state_flag_1
  -> state_machine_step_1_to_5

command_dispatch_area_schedule_a/b
  -> memory_clear_1024_bytes
  -> state_flag_1

peripheral_init_08011718
  -> GPIO mask helpers
  -> peripheral baud/config helper
  -> SPI/register write setup

spi_register_write_16bit
  -> 16-bit register/index write
  -> peripheral enable/disable helpers

manual wheel mixer
  -> left/right wheel signed targets
  -> ±650 clamp
```

This chain shows state-to-output behavior even without exact GPIO pins:

1. A manual command changes firmware state.
2. The command dispatch calls a state/flag helper.
3. Peripheral setup and register-write helpers update external devices.
4. Wheel mixer functions derive left/right signed targets.
5. State machine functions apply or clear those targets during polling.

The APK confirms `Y1` forward, `Y2` reverse, `Y3` left, `Y4` right,
`Y5` automatic, `Y6` manual, `Y7` home, and `Y8` blade. The firmware
decompilation does not expose exact GPIO pins, but it proves the motor software
uses signed ±650 wheel-speed values and differential mixing.

## Control-loop status

The control loop is partially mapped, not fully reconstructed:

| Loop stage | Evidence | Status |
| --- | --- | --- |
| Command entry | APK Y0-Y8 builder and firmware state dispatch | mapped |
| State transition | `FUN_080029f4`, `FUN_080034a0`, `FUN_0800f528` | partially mapped |
| Differential mixer | `FUN_0800bae8`, `FUN_0800bb74`, `FUN_0800b778` | mapped |
| ±650 clamp | repeated `0x28a` clamp checks | mapped |
| Periodic update | `FUN_0800f62c`, `FUN_0800c004`, and reset-call graph | partially mapped |
| Peripheral writes | `FUN_080109f4` repeated register writes | partially mapped |
| GPIO pin output | `FUN_08010010`, `FUN_08010030`, `FUN_08010050` | bank/bit evidence only |
| PWM timer channels | no exact timer/CCR mapping | unknown |
| Motor driver pins | no exact GPIO pin or H-bridge net mapping | unknown |

## What is still unknown

- exact MCU model
- GPIO-to-motor driver mapping
- left/right motor H-bridge pins
- PWM timer/channel assignment
- blade PWM/enable pin
- ultrasonic trigger/echo pins
- rain/touch/pressure GPIO pins
- compass/I2C pins
- motor driver IC name
- motor current sensor ADC channels
- UART TX/RX pins
- external SPI CS/SCK/MOSI/MISO pins
- boot pins and option bytes

## Safe next evidence

The exact pin set requires one or more of:

1. MCU part number or boot ROM header
2. Board schematic or netlist
3. Peripheral register constants in Ghidra cross-references
4. GPIOA/B/C/AFR register writes
5. Timer CCR/ARR setup for PWM channels
6. SPI/I2C/UART peripheral registers
7. ADC channel tables
8. MCU datasheet or HAL `SystemInit` constants

Do not infer the pinout from reset-vector or peripheral address constants alone.
