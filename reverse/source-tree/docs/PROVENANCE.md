# Provenance

- Firmware image: `SmartMowerPlusV3.0.7.AES` (sha256
  `26f2e967afe89848ff167b9f849de326756e8b49bab50d521cb3f7cd5996ebf2`)
- Raw binary import: file offset `0x400` mapped to address `0x08000000`
  (the file has a 0x400-byte header before the Cortex-M vector table;
  verified by reading the raw bytes at that offset: initial SP
  `0x20000f60`, reset vector `0x08006145` (Thumb))
- Language/compiler: Ghidra 12.2, `ARM:LE:32:Cortex` / `default`
- Function discovery: automatic analysis from the reset vector found 233
  functions; 21 further addresses needed manual seeding (own Thumb
  function starts not reached by direct branch/call analysis, almost
  certainly because they are invoked only through runtime function-pointer
  tables) — total 254. Every `FUN_xxxxxxxx` referenced by any fragment has
  its own fragment; there are no unresolved function calls.
- Export: 254 function-level pseudo-C fragments, via
  `../ExportAllByAddress.java`

This export was regenerated from scratch (fresh Ghidra project, fresh
import, fresh auto-analysis) to replace an earlier export whose local,
untracked files could not be independently verified. The two functions this
project's Arduino firmware depends on most directly (`FUN_0800bae8`,
`FUN_0800bbfc`) decompiled byte-for-byte identically to the prior export,
and every peripheral address this project cites (GPIOE2/3/4, PD4, TIM4,
RCC, SPI3+PA15) re-resolved to the same values via
`../scripts/resolve_dat_symbols.py`, which reads the raw firmware bytes
directly and does not depend on Ghidra's output at all.

This is reconstructed reverse-analysis content, not original source and not buildable firmware.
