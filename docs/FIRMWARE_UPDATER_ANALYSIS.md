# MowerUpdateV1.1 firmware updater analysis

## Scope

This is a static-only assessment of:

```text
MowerUpdateV1.1(1) 2018.exe
SHA-256 fbb5dfa2ca7938bcf1b6129a6e4f91a9a4f95c9cb040762a8389180b9cfa56cc
```

The executable was not run. Its authenticity and safety are not established.
Static evidence does not prove that every firmware image accepted by the
program is compatible or correctly signed.

## Identification

- PE32 32-bit Windows GUI executable
- Microsoft Foundation Classes application
- PE build timestamp: 2017-12-05 12:39:39 UTC
- Unsigned: no Authenticode/security directory
- Debug PDB path:
  `E:\Work\Software\MowerUpdate\MowerUpdate2\Release\MowerUpdate.pdb`
- UI class names:
  - `CMowerUpdateApp`
  - `CMowerUpdateDlg`
- Import libraries include `WS2_32.dll`, `KERNEL32.dll`, `SHELL32.dll`, and
  the Microsoft file/UI APIs.

## OTA evidence

The executable contains explicit update UI strings:

```text
Firmware update failed!
Device is being updated: %d Total: %d
Firmware update is successful!
Update file into this box
```

It also contains:

- TCP target `192.168.4.1`
- WinSock imports for `socket`, `connect`, `send`, `recv`, `sendto`,
  `recvfrom`, `select`, and `bind`
- File APIs for `CreateFileW`, `ReadFile`, `WriteFile`, `GetFileSize`,
  `FindFirstFileW`, and `GetTempFileNameW`
- MFC socket classes `CAsyncSocket` and `CSocket`
- MFC file class `CFile`

The implementation is therefore not a text-only Wi-Fi provisioning tool. It
contains a separate OTA/update state machine.

## Observed wire construction

The packet constructor creates a Miotlink VSP frame of 208 bytes:

```text
offset 0-1:   30 68
offset 2-3:   00 d0
offset 8:     65
offset 10-11: 00 c8
offset 15:    01
offset 20+:   Miotlink body
```

Offsets `8` through the end are XORed with `0x30`.

The body begins with:

```text
CodeName=GetUartData&Chn=0&Len=138&UserBinaryData=
```

The remaining 138 bytes are the inner update payload. The constructor then
sends 208 VSP bytes to the fixed mower AP address.

The receive loop:

1. Sends the constructed frame.
2. Calls `recv` for up to `0x400` bytes.
3. Requires exactly `84` received bytes in one examined success path.
4. Compares a response prefix against bytes corresponding to `vuuq=:`.
5. Increments progress and repeats until the complete file is consumed.
6. Reports success or the firmware-update failure UI.

These details are strong reverse-engineering evidence, but the inner firmware
block layout, checksum, acknowledgment semantics, transfer size, and restart
sequence need controlled packet capture or firmware-image analysis before they
should be implemented.

## Proven vs. unknown

| Item | Status |
| --- | --- |
| OTA/update implementation exists | Proven by static code evidence |
| Uses Wi-Fi AP `192.168.4.1` | Proven |
| Uses TCP/WinSock | Proven |
| Uses Miotlink VSP framing | Proven |
| Firmware file read from disk | Proven |
| Firmware block transfer loop | Proven |
| Block/checksum format | Unknown |
| Firmware file format/signing | Unknown |
| ACK/NACK protocol | Partial: 84-byte response and `vuuq=:` check |
| Safe download source | Unknown |
| Executable authenticity | Unverified |

## Firmware binary identification

The executable does not expose an embedded, clearly identifiable firmware
image:

- No resource is named or labeled as firmware, M10, M10_1.5.4, or E1750.
- No `.bin`, `.hex`, `.s19`, `.elf`, `.fw`, `.img`, or `.dat` path is stored as
  a clear ASCII resource string.
- No standard firmware magic or archive signature is present as a dedicated
  resource. In particular, the PE resources contain dialogs, icons, accelerators,
  and UI assets, not an obvious firmware payload.
- The file APIs indicate that the image is selected and read from disk at
  runtime. The updater UI refers to "Update file into this box."

This means the executable is a firmware-transfer client, not a firmware
payload/package. The firmware binary must be supplied separately and was not
identified from this download.

Candidate firmware identification evidence would include:

| Evidence | Meaning |
| --- | --- |
| File name or source URL | Download provenance |
| File SHA-256 | Exact image identity |
| File size | Format/partition-size clue |
| Intel HEX, ELF, or raw-binary magic | File format |
| Embedded target/model/version strings | Compatibility clue |
| Embedded CRC/checksum and base address | Transfer metadata |
| Captured first block | Update protocol and image boundaries |

The downloaded executable alone cannot identify or verify the firmware image
it would send. Treat any separate `.bin`, `.hex`, or unknown file as
untrusted until format, target model, checksum, and signing status are
verified.

### `.AES` candidate file

A separate file named `SmartMowerPlusV3.0.7.AES` was downloaded:

| Item | Value |
| --- | --- |
| Size | `124,928` bytes |
| SHA-256 | `26f2e967afe89848ff167b9f849de326756e8b49bab50d521cb3f7cd5996ebf2` |
| SHA-1 | `416335c99800a4b987534449221f27f8e1b2f9b6` |
| `file` classification | `data` |
| Block alignment | 16-byte aligned: `124,928 % 16 = 0` |
| Whole-file Shannon entropy | `6.635` bits/byte |

The file is not an identifiable standard encrypted-container format:

- No `Salted__` OpenSSL header
- No ZIP, gzip, 7-Zip, RAR, ELF, MZ, or Intel-HEX signature
- No matching `.aes`/AES key, IV, or PEM metadata
- The first 16 bytes are random-looking:
  `59474b4af40032faca191bcbf1ce79f1`
- The last 16 bytes are repeated `ff` bytes
- The file contains 62 complete 16-byte zero blocks and 33 repeated
  `cdcd...cdcd` blocks

Despite the high entropy, the file is not uniformly random. It begins with
apparent random/custom cipher bytes, then contains a structured and repeated
region including `cdcd` fill near `0x1e0–0x3ff`, followed by ARM Thumb-like
machine-code patterns beginning around `0x400`. This strongly suggests either
a custom encrypted firmware container or an image with encrypted/compressed
sections and an external loader/table.

### STM32/Cortex-M identification

The file has strong evidence of a Cortex-M STM32-style firmware image:

| Evidence | Observed value |
| --- | --- |
| Main vector-table candidate | File offset `0x400` |
| Initial SRAM stack pointer | `0x20000f60` |
| Thumb reset vector | `0x08006144` |
| Likely Flash base | `0x08000000` |
| Likely payload span | `123,904` bytes after the `0x400` offset |
| Thumb instruction patterns | `push`, `push-wide`, `bx lr`, `nop`, and `BL/branch`-adjacent code |
| Peripheral constants | STM32 peripheral addresses such as `0x40000000`, `0x40021000`, `0x40022000` |
| Vector handlers | Repeated `0x0800615f` handlers and additional flash handlers |

Assuming file offset `0x400` maps to Flash address `0x08000000`, the updater
payload would represent Flash through approximately `0x0801e3ff`:

```text
file 0x400 -> Flash 0x08000000
file 0x500 -> Flash 0x08000100
file 0x800 -> Flash 0x08000400
file 0x1e700 -> Flash 0x0801e300
```

This does not identify the exact STM32 MCU part. It proves that the candidate
payload contains Cortex-M vector-table and Thumb instruction structure. The
specific MCU family, Flash capacity, RAM capacity, boot pins, option bytes,
signature, and firmware version remain unknown.

The `.AES` file is not therefore just a random encrypted blob by the currently
observable evidence. It is more likely one of:

1. A custom container with a header/encryption region before a raw STM32 image
2. An image encrypted or modified in sections while preserving MCU code layout
3. A flash-dump/export with padded fill and target metadata
4. A custom firmware package that has been decoded or XORed only in part

The `.AES` filename and filename text `V3.0.7` are not enough to establish
compatibility. `V3.0.7` may identify a smart-mower application, firmware
package, or completely separate product revision. No `M10`, `M10_1.5.4`, or
`E1750` metadata was found in the file.

Do not rename or decrypt the file based on the extension alone. The extension
does not prove AES encryption, and no key or IV was found. Decrypting or
executing it safely requires the updater, a firmware key, or a documented
container format.

## File-read clue

The executable imports and uses generic file APIs:

- `CreateFileW`
- `GetFileSize`
- `ReadFile`
- `SetFilePointer`
- `CFile`
- `CFileDialog`
- `GetOpenFileNameW`

The UI contains these distinct outcomes:

```text
Failed to open file!
Failed to read file!
Read the file successfully!
```

The string table also exposes a generic open/save dialog label:

```text
All Files (*.*)
Update file into this box
```

No `.bin`, `.hex`, `.s19`, `.elf`, `.fw`, `.img`, or `.dat` file filter or
model-specific filename pattern was found. This indicates that the application
likely accepts a raw or custom firmware file through an unrestricted file
dialog, but it does not validate or identify the selected file at the binary
format level based on embedded code strings.

The update loop reads source bytes and copies them into VSP inner payload
blocks. Static disassembly shows file-size comparisons and progress counting;
it does not identify a known firmware format such as ELF or Intel HEX. A file
name, extension, or file dialog selection alone therefore cannot identify the
image version or target model.

What can be identified from a selected image:

1. Exact SHA-256 hash
2. Exact file size
3. Known magic at offset `0`, if present
4. Embedded target/version strings
5. Intel HEX records or ELF headers, if present
6. Raw-binary base address and layout, if the format is known
7. Checksums or signatures, if the format contains them

The transfer packet and the firmware file are separate objects. The executable
is the transfer client; the unidentified image is the update payload.

## Safety assessment

- Do not execute the executable until it is tested in an isolated Windows VM.
- Do not execute it against the physical mower while the blade or movement
  systems are active.
- Keep the mower in sight and preserve a physical stop method.
- Virus/Authenticode verification is not available from the static evidence:
  the executable is unsigned.
- The 2017 tool predates this mower's documented `M10_1.5.4` protocol
  observations and may use a different firmware image layout.
- Do not reuse the transfer packet format until ACK and block boundaries have
  been verified on captured traffic.

## Recommended next step

Run the updater only in an isolated Windows VM or a packet-capture environment,
with Wireshark enabled, while the mower is in a safe AP-update state. Capture:

- Selected update filename and exact file SHA-256
- File size and first 512 bytes
- Any file-format or target strings visible in the selected image
- TCP destination and source ports
- Complete VSP frames
- First 208-byte packet
- Subsequent block packets
- ACK/NACK response frames
- Final success/failure response

Do not send captured or reconstructed frames to the mower until block length,
checksums, firmware compatibility, and ACK semantics are validated.

## Read-only analysis toolchain

A local read-only analyzer is available:

```bash
python3.12 tools/analyze_stm32_firmware.py \
  /Users/Simon.Pilepich/Downloads/SmartMowerPlusV3.0.7.AES
```

It reports:

- file size and SHA-256
- Shannon entropy
- zero/`ff` block counts
- likely Cortex-M vector tables
- stack-pointer/reset-vector pairs
- common Thumb prologue/opcode counts
- Flash-address constants

An optional split command preserves a copy of bytes after a selected offset:

```bash
python3.12 tools/analyze_stm32_firmware.py \
  /Users/Simon.Pilepich/Downloads/SmartMowerPlusV3.0.7.AES \
  --split-offset 0x400 \
  --output /tmp/SmartMowerPlusV3.0.7.raw.bin
```

The split command only writes a local analysis file; it does not write to the
mower, flash an MCU, decrypt the source, or execute the firmware.

The current candidate ranker identifies file offset `0x400` as the preferred
vector table:

```text
SP:       0x20000F60
Reset:    0x08006144
Thumb:    set
```

## Generated disassembly artifacts

Two disassembly artifacts were generated locally:

| Artifact | Content |
| --- | --- |
| [SmartMowerPlusV3.0.7.thumb.asm](../.copilot/session-state/88b113c8-adb8-4ddc-8d75-e1ea9e0ae56f/files/SmartMowerPlusV3.0.7.thumb.asm) | Linear Thumb disassembly from file offset `0x400` |
| [SmartMowerPlusV3.0.7.reset-handler.asm](../.copilot/session-state/88b113c8-adb8-4ddc-8d75-e1ea9e0ae56f/files/SmartMowerPlusV3.0.7.reset-handler.asm) | Thumb disassembly at reset vector `0x08006144` |

These are assembly listings, not decompiled C/C++ source. The reset-vector
listing begins with a dispatch function that:

- switches on values `1`, `7`, `11`, `13`, `14`, and `0x110`
- reads byte/halfword state fields at offsets `0x0c` through `0x16`
- writes several RAM/global locations
- calls Flash routines around `0x80017c0`, `0x800bff8`, `0x800f528`,
  `0x80118a8`, and `0x800916c`
- restores a saved state and returns through `pop {r4, pc}`

The meanings of the dispatch values and the state fields are not yet proven.
They must be recovered through cross-references, symbol strings, memory labels,
and a complete decompiler such as Ghidra or Radare2.

## Generated pseudo-C and inferred C++ source

Ghidra produced 203 pseudo-C function listings:

| Artifact | Status |
| --- | --- |
| [SmartMowerPlusV3.0.7.ghidra-c.txt](../reverse/SmartMowerPlusV3.0.7.ghidra-c.txt) | 203 Ghidra pseudo-C functions at assumed Flash base `0x08000000` |
| [SmartMowerPlusV3.0.7.function-index.txt](../reverse/SmartMowerPlusV3.0.7.function-index.txt) | Address/name index for all 203 pseudo-C functions |
| [SmartMowerPlusV3.0.7.reset-function.ghidra-c.txt](../reverse/SmartMowerPlusV3.0.7.reset-function.ghidra-c.txt) | Forced reset-handler pseudo-C at `0x08006144` |
| [SmartMowerPlusV3.0.7.reset_dispatch.inferred.cpp](../reverse/SmartMowerPlusV3.0.7.reset_dispatch.inferred.cpp) | Small hand-written C++ inference from the reset pseudo-C |
| [SmartMowerPlusV3.0.7.api-entry-name-map.txt](../reverse/SmartMowerPlusV3.0.7.api-entry-name-map.txt) | Conservative function-name matches from direct code evidence |
| [ApplyInferredNames.java](../reverse/ApplyInferredNames.java) | Repeatable Ghidra headless script that applies 17 `INFERRED_*` labels |
| [egrobot-6.1.1-command-map.md](../reverse/egrobot-6.1.1-command-map.md) | Decompiled APK command map for `Y/W/V/R/S/F/T/O/N` |
| [SmartMowerPlusV3.0.7.api-entry-name-map.txt](../reverse/SmartMowerPlusV3.0.7.api-entry-name-map.txt) | Conservative API-entry-style function-name matches |
| [SmartMowerPlusV3.0.7.xrefs.txt](../reverse/SmartMowerPlusV3.0.7.xrefs.txt) | Direct Ghidra callers of likely API/state functions |
| [STM32_DRIVER_PIN_INFERENCE.md](../reverse/STM32_DRIVER_PIN_INFERENCE.md) | Motor, GPIO, peripheral and pin confidence report |
| [SmartMowerPlusV3.0.7.callgraph.txt](../reverse/SmartMowerPlusV3.0.7.callgraph.txt) | Recursive 46-node Ghidra call graph |
| [ExportCallGraph.java](../reverse/ExportCallGraph.java) | Repeatable Ghidra recursive call graph script |
| [source-tree/](../reverse/source-tree/) | Generated per-function pseudo-C source tree |

### APK/API-to-firmware command correlation

The APK declares the following public inner marks:

```text
Y, W, R, S, F, V, N, O, T
```

No additional outer action mark is visible in the APK source. The firmware
pseudo-C instead contains internal numeric branches such as `1`, `7`, `11`,
`13`, `14`, and `0x110`; these do not establish a new UART command. They are
likely state-machine, UI, schedule, or peripheral selectors.

This evidence is insufficient to claim undocumented UART API commands. To
claim a new command, one of the following is required:

- an APK call that sends an unknown mark
- a firmware function string/match for the mark
- a captured wire frame containing a new mark
- a verified Ghidra parser that routes a mark into a function

The Ghidra pseudo-C is generated reverse-analysis output, not original source
code. Ghidra names, types, register spill values, and global labels are
artifacts of decompilation and may be wrong.

The inferred C++ file is not buildable firmware source: it contains unresolved
`FUN_*` externals and `DAT_*` globals. It passed host `clang++` syntax checking,
but it has not been linked, type-verified against the MCU, or compared with
the original binary. It must not be flashed, signed, or submitted as a
source-equivalent firmware implementation.

To produce genuine source-equivalent C++, the reverse-analysis pipeline still
needs:

1. exact MCU/part number and linker map
2. exact image base and image split offset
3. decrypted/definitive firmware bytes
4. startup vector and linker-script reconstruction
5. resolved HAL/peripheral register model
6. cross-referenced function names and globals
7. data-segment and RAM map
8. reproducible build and binary-diff verification

It does not prove that offset `0x400` is the correct container-to-Flash
offset. A decompiler and ARM/GNU toolchain must be matched to an exact MCU
model and image base. Recompilation requires:

1. An exact STM32 MCU part number
2. A confirmed vector-table/base-address offset
3. A confirmed linker region, Flash size, RAM size, and memory-mapped peripherals
4. Raw/decrypted firmware bytes
5. Debug symbols or inferred function boundaries
6. A per-chip startup, HAL, interrupt, and linker script
7. Verified output CRC/signature and firmware container format

The current static data proves likely Cortex-M machine code, but it does not
prove exact source, exact MCU, or a compatible rebuild signature.
