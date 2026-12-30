# Step 6: PPU Registers and Timing Implementation Plan

**Goal:** PPU registers, VRAM, OAM DMA, vblank and NMI.

**Architecture:** `Ppu` implements `IoDevice` and reads CHR from the bus's
cartridge. `Console` owns bus, PPU and CPU and clocks the PPU after each CPU step.

**Spec:** `docs/superpowers/specs/2026-12-30-step6-ppu-registers-design.md`

## Global constraints

- No external dependencies. Use the aliases in `include/types.h`.
- Instruction cycle counts do not change.
- Synthetic test data only; no ROMs or logs in the repository.

## Tasks

Each task is test-first: write the test, see it fail, implement, see it pass.

- [x] **1. Cartridge PPU side.** `Mirroring`, `mirroring()`, `ppu_read`,
  `ppu_write`; CHR ROM is read-only. `Bus::cartridge()`.
- [x] **2. Registers and VRAM** (`include/ppu.h`, `src/ppu.cpp`,
  `tests/test_ppu.cpp`): all eight registers, mirroring, palette, peek.
- [x] **3. Timing** : `tick()`, vblank, `take_nmi()`, odd-frame skip.
- [x] **4. OAM DMA:** `$4014` in `Bus`, stall in `Cpu6502::step()`.
- [x] **5. Console** (`include/console.h`, `src/console.cpp`,
  `tests/test_console.cpp`): reset offset, clocking, NMI end to end.
- [x] **6. Docs:** README, `CLAUDE.md` and `AGENTS.md` file lists.

## Verification

```sh
cmake -S . -B build
cmake --build build
cmake --build build --target check                                   # ends "Failures: 0"
./build/nes_emulator --nestest roms/nestest.nes roms/nestest.log     # Matched 8991
```
