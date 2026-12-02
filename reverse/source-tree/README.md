# SmartMowerPlus V3.0.7 reconstructed source tree

This generated tree contains Ghidra pseudo-C source fragments. It is an analysis artifact,
not original source code and not a buildable firmware replacement.

See `docs/BUILD.md` before using any file.

The separate [STM32duino bench sketch](../arduino/README.md) implements the
version query without compiling these analysis fragments.

## State selector locations

See [docs/STATE_SELECTOR.md](docs/STATE_SELECTOR.md) for the exact pseudo-C
files and branch values corresponding to firmware state selectors.

## Readable reconstructed model

The following are not original firmware files, but they are understandable
host-readable reconstructions:

- `include/wheel_mixer.hpp`
- `src/wheel_mixer.cpp`
- `tests/wheel_mixer_test.cpp`
- `include/uart_frame.hpp`
- `src/uart_frame.cpp`
- `tests/uart_frame_test.cpp`

They express only the differential wheel mixing found in Ghidra:

- signed left/right wheel targets
- forward and reverse base-speed behavior
- left/right steering difference
- ±650 clamp

The tagged Ghidra files such as `src/fun_0800bae8.cpp` and
`src/fun_0800bb74.cpp` remain pseudo-C, not original source.

## Readable inferred wheel model

The pseudo-C is a generated artifact. The separate
`src/wheel_mixer.hpp` and `src/wheel_mixer.cpp` files provide a clear,
commented model of the two differential wheel mixer functions:

- `0x0800bae8`: combines base speed with steering/direction
- `0x0800bb74`: produces independent left/right targets
- Clamp: `-650` through `+650`
- APK mapping: Y1 forward, Y2 reverse, Y3 left, Y4 right

These files are inferred and not original firmware source.
