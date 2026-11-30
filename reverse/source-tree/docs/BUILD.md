# Firmware source-tree reconstruction status

This directory is a generated reverse-analysis source tree, not original firmware source.

Third-party decompiler exports are retained locally and excluded from the public
repository. The export scripts, analysis notes, and inferred host models are
included; links to local pseudo-C exports require regenerating those artifacts.

## Generated content

- `src/fun_<address>.cpp`: one Ghidra pseudo-C function per address
- `include/firmware_types.hpp`: generated Ghidra pseudo-types
- `include/firmware_globals.hpp`: unresolved global declarations
- `include/firmware_functions.hpp`: unresolved function declarations
- `docs/FUNCTION_INDEX.md`: address/name list

## Known limitations

- No exact MCU/board linker model
- No original function names or types
- No exact globals/data-segment addresses
- No original header files
- No confirmed build target or startup code
- No binary/CRC/signature compatibility proof

Do not compile, sign, flash, or execute this tree as firmware.

## Compilation evidence

| Item | Status |
| --- | --- |
| ARM GNU toolchain | Installed |
| Ghidra decompiler export | Complete for 212 function fragments |
| Host wheel-mixer test | Passes |
| Host state-machine test | Passes |
| Exact MCU linker model | Unknown |
| Original startup/linker script | Unknown |
| Original C++ source | Not reconstructed |
| Original globals | 488 unresolved |
| Original function calls | 194 unresolved function declarations |
| Byte-for-byte rebuild | Not possible with current evidence |
| Compatible firmware signature | Not produced |

## Host-only subset

The source tree can build only host-readable inferred behavior:

- `src/wheel_mixer.cpp`
- `src/state_machine_inferred.cpp`
- `tests/wheel_mixer_test.cpp`
- `tests/state_machine_inferred_test.cpp`

These host-only tests are not firmware modules and do not prove binary
compatibility.
