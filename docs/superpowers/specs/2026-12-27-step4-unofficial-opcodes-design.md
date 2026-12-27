# Step 4: Unofficial Opcodes and Full nestest Validation — Design Spec

**Date:** 2026-12-27
**Status:** Proposed

## Project review

Reviewed at `7af0b7b`.

### What works

- All official 6502 opcodes, with instruction-level cycle counts.
- iNES mapper 0 (NROM) loading, with RAM mirroring and read-only PRG ROM.
- A trace validator and CLI that compare PC, A, X, Y, P, SP and CYC.
- 61 tests pass. A `-Wall -Wextra -Wpedantic` build has no warnings.

### Measured nestest state

Run against `nestest.nes` and its canonical log:

- The first 5,003 of 8,991 records match.
- Record 5004 stops on unsupported opcode `$04`, an unofficial NOP.
- A throwaway harness that emulated the unofficial opcodes matched all 8,991
  records, with `$0002 = $00` and `$0003 = $00`. The official opcodes therefore
  have no further mismatches in this trace.

This closes the README's first "next step" (run nestest and address
mismatches) for official opcodes.

### Gaps (not part of this step)

These matter once the PPU arrives:

- `Bus::read` is `const`. PPU register reads have side effects, and the trace
  validator needs a separate side-effect-free read.
- Store instructions read their target address first, through the shared
  addressing-mode helpers. `STA $2007` would then advance the PPU address.
- There is no reset vector, NMI or IRQ. `reset()` takes a start address.
- `step()` runs any unimplemented opcode as a 2-cycle NOP without reporting it.

Housekeeping:

- There is no CI.
- `nes_emu.txt` is a third-party article (author "qeed") committed to the repo.
  Check that redistributing it is allowed, or replace it with a link.
- `AGENTS.md` does not mention the cartridge loader or validator.

## Goal

Pass the complete nestest trace: 8,991 records.

## Scope

The 76 unofficial opcodes the trace uses:

| Group | Count | Behaviour |
|-------|-------|-----------|
| NOP variants | 23 | Consume operand, change nothing |
| SBC `$EB` | 1 | Same as `SBC #imm` |
| LAX | 6 | Load A and X |
| SAX | 4 | Store `A & X`, no flags |
| SLO, RLA, SRE, RRA, DCP, ISC | 42 | Read-modify-write, then an ALU operation on A |

nestest logs ISC as `ISB`.

### Out of scope

The other 29 opcodes (12 JAM/KIL, 4 more immediate NOPs, and ANC, ALR, ARR,
XAA, LXA, AXS, LAS, AHX, SHX, SHY, TAS) are not in the trace. They stay
rejected by `Cpu6502::supports_opcode`. PPU, APU and interrupts are later
steps.

## Architecture

- Unofficial handlers live in a new `src/cpu_unofficial.cpp`, so `cpu.cpp`
  (707 lines) does not grow further. `build_table()` calls one function there
  to register them.
- Handlers are member templates over the addressing mode (and, for
  read-modify-write, the operation). This avoids about 70 near-identical
  one-line functions.
- They reuse the existing addressing modes, shift helpers, `adc` and `compare`.
- Cycle accounting stays instruction-level. Dummy writes are not emulated.

## Roadmap after this step

1. **Step 5, bus and interrupt preparation:** side-effect-aware reads, stores
   that do not read, reset vector, NMI and IRQ.
2. **Step 6, PPU registers and timing:** `$2000`–`$2007`, VRAM, vblank and NMI.
3. **Step 7, rendering:** background, then sprites, then a window and
   controller input. This is where a first external dependency (such as SDL)
   would need a decision.
4. APU and more mappers.

CI (build and test on each pull request) is small and independent, and can be
done at any point.
