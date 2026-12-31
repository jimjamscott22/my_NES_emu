# Step 6: PPU Registers and Timing — Design Spec

**Date:** 2026-12-30
**Status:** Proposed

## Intent

Give programs a PPU to talk to: the registers at `$2000`–`$2007`, OAM DMA at
`$4014`, VRAM, and the vblank flag and NMI that games time themselves by. Drawing
pixels, a window and controllers are Step 7.

## Goals

- Every register read and write has its side effects.
- Vblank sets and clears at the right dot and raises NMI when enabled.
- Instruction-level CPU behaviour and the nestest trace are unchanged.
- Tests use synthetic data only.

## Non-goals

- Background and sprite rendering, sprite 0 hit, sprite overflow.
- Window, controllers, APU, more mappers, PAL timing.
- Cycle-by-cycle CPU or bus emulation.

## Design

### 1. `Ppu`, an `IoDevice`

`Ppu` implements the port from Step 5, so the bus needs no new routing for
`$2000`–`$3FFF`.

| Register | Behaviour |
|----------|-----------|
| `$2000` PPUCTRL | Sets the nametable bits of `t`, the address increment (1 or 32) and NMI enable. |
| `$2001` PPUMASK | Stored. Greyscale masks palette reads; the render bits drive the odd-frame skip. |
| `$2002` PPUSTATUS | Top three bits are flags. A read clears vblank and the write toggle. |
| `$2003` OAMADDR | Sets the OAM address. |
| `$2004` OAMDATA | A write stores and increments; a read does not increment. Attribute bytes read with bits 2–4 clear. |
| `$2005` PPUSCROLL | Two writes into `t` and fine X, through the shared write toggle. |
| `$2006` PPUADDR | Two writes, high then low; the second copies `t` to `v`. |
| `$2007` PPUDATA | Reads are buffered below `$3F00`. Palette reads are immediate and fill the buffer from the nametable underneath. Both directions advance `v`. |

The last value on the PPU's data bus is kept. Write-only registers read back as
that value, as do the unused bits of `$2002` and palette reads.

### 2. VRAM

- `$0000`–`$1FFF`: the cartridge's CHR. CHR ROM ignores writes; CHR RAM keeps them.
- `$2000`–`$3EFF`: nametables, mirrored as the iNES header says (horizontal,
  vertical or four-screen).
- `$3F00`–`$3FFF`: 32 six-bit palette entries. `$3F10/14/18/1C` are the same
  cells as `$3F00/04/08/0C`.

`Cartridge` gains `ppu_read`, `ppu_write` and `mirroring`. `Bus::cartridge()`
lets the PPU use the cartridge the bus owns.

### 3. Timing

NTSC: 262 scanlines of 341 dots, three dots per CPU cycle. Vblank sets at
scanline 241 dot 1. Vblank, sprite 0 hit and overflow clear at scanline 261
dot 1. With rendering enabled, odd frames drop the last pre-render dot.

The NMI output is `vblank && PPUCTRL bit 7`. Each rising edge latches one NMI,
so enabling NMI during vblank raises it at once, and toggling the bit raises it
again.

### 4. `Console`

Something has to clock the PPU and carry its NMI to the CPU. `Console` owns the
bus, PPU and CPU:

- `reset()` resets both chips, then runs the PPU for the 7 reset cycles that the
  CPU counter leaves out, so it starts at dot 21.
- `step()` runs one `Cpu6502::step()`, advances the PPU three dots for each cycle
  spent, then passes on a latched NMI.
- The bus sees the PPU through a small port owned by `Console`. Before a register
  access it runs the PPU up to the instruction's last cycle, which is when most
  loads and stores touch memory.

### 5. OAM DMA

With a PPU attached, writing `XX` to `$4014` copies `$XX00`–`$XXFF` through
`$2004`, starting at the current OAM address. The CPU is stalled 513 cycles, or
514 if the writing instruction ends on an odd cycle, counting the reset cycles.
The bus does the copy and the CPU adds the stall.

## Approaches

**Clocking the PPU**

| Approach | Trade-off |
|----------|-----------|
| Catch up after each instruction only | Smallest. A register access sees the PPU as it was when the instruction started, up to 12 dots early, and blargg's `vbl_clear_time` fails. |
| **Also catch up before each register access** (chosen) | A few lines in `Console`; the bus and PPU do not change. Exact for loads and stores without a page crossing, approximate for the rest. |
| Cycle-accurate bus, three dots per access | Correct, but a rewrite of the CPU core. |

**Wiring NMI**

| Approach | Trade-off |
|----------|-----------|
| **`Ppu::take_nmi()`, polled by `Console`** (chosen) | The PPU knows nothing about the CPU and is testable alone. |
| PPU holds a CPU reference or callback | One less call, but couples the chips. |

## Known limitations

- Register accesses happen at the instruction's last base cycle, so a page-crossing
  load is one cycle early and a read-modify-write does not show its real pattern.
- NMI is taken straight after the instruction that raised it; hardware may run one
  more instruction first.
- Reading `$2002` within a dot or two of vblank does not suppress the flag or NMI.
- Writes to `$2000`, `$2001`, `$2005` and `$2006` are not ignored during the
  first 29,658 cycles after power-on.
- The data-bus value never decays.
- `$2004` and `$2007` behave the same during rendering as outside it, and OAMADDR
  is not cleared during sprite fetches.
- DMC DMA is not emulated.
