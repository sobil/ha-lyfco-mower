# State selector and command branches

The strongest firmware state-selector locations are:

| Address | Pseudo-C file | Branch values |
| --- | --- | --- |
| `0x08006144` | [fun_08006144.cpp](../src/fun_08006144.cpp) | `1`, `7`, `11`, `13`, `14`, `0x110` |
| `0x080029f4` | [fun_080029f4.cpp](../src/fun_080029f4.cpp) | `1`, `7`, `11`, `13`, `14` |
| `0x080034a0` | [fun_080034a0.cpp](../src/fun_080034a0.cpp) | `1`, `7`, `11`, `13`, `14` |
| `0x08007530` | [fun_08007530.cpp](../src/fun_08007530.cpp) | `0x110` plus low-state bits |
| `0x080076fc` | [fun_080076fc.cpp](../src/fun_080076fc.cpp) | `1`, `7`, `11`, `13`, `14` |
| `0x08007acc` | [fun_08007acc.cpp](../src/fun_08007acc.cpp) | `1`, `7`, `11`, `13`, `14` |
| `0x0800f528` | [fun_0800f528.cpp](../src/fun_0800f528.cpp) | state `1` through `6` |

These are internal numeric selectors, not confirmed new outer UART commands.
The public APK action mapping is:

| APK action | UART command |
| --- | --- |
| Forward | `Y1` |
| Reverse | `Y2` |
| Left | `Y3` |
| Right | `Y4` |
| Automatic | `Y5` |
| Manual | `Y6` |
| Home | `Y7` |
| Blade | `Y8` |
| Stop | `Y0` |

Verified against the from-scratch regenerated export (see
`docs/PROVENANCE.md`): every branch value above still appears at the same
address in a completely independent re-decompilation of the firmware
binary.
