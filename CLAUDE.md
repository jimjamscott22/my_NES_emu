# CLAUDE.md

C++20 NES emulator (6502 CPU) built with CMake. No external dependencies.

## Commands

```sh
cmake -S . -B build           # configure (once)
cmake --build build           # build all targets
./build/nes_emulator          # run emulator
cmake --build build --target cpu_tests && ./build/cpu_tests   # build & run tests
cmake --build build --target check   # alias for above
```

## Architecture

| Path | Purpose |
|------|---------|
| `include/cpu.h`, `include/bus.h`, `include/cartridge.h`, `include/validation.h`, `include/io_device.h`, `include/ppu.h`, `include/console.h`, `include/types.h` | Public interfaces; `u8`/`u16`/`u64` type aliases live in `types.h` |
| `src/cpu.cpp`, `src/cpu_unofficial.cpp`, `src/bus.cpp`, `src/cartridge.cpp`, `src/validation.cpp` | CPU, unofficial opcodes, bus, mapper-0 loader and trace validator, compiled into `nes_core` |
| `src/ppu.cpp`, `src/console.cpp` | PPU registers, VRAM and timing; CPU/PPU/bus wiring (also in `nes_core`) |
| `src/main.cpp` | `nes_emulator` executable entry point |
| `tests/test_cpu.cpp`, `tests/test_cpu_unofficial.cpp` | CPU opcode tests |
| `tests/test_cartridge.cpp`, `tests/test_validation.cpp` | Cartridge/bus and trace validator tests |
| `tests/test_bus.cpp`, `tests/test_interrupts.cpp` | Bus port and CPU reset/interrupt tests |
| `tests/test_ppu.cpp`, `tests/test_console.cpp` | PPU register and timing tests; CPU and PPU together |
| `tests/test_framework.*` | Zero-dependency test harness (no external libs) |

## Code Style

- C++20, 4-space indent, braces on same line
- `PascalCase` for types (`Cpu6502`, `StatusFlag`), `snake_case` for functions/variables
- Use `u8`, `u16`, `u64` from `include/types.h` — never raw `uint8_t` etc.
- Opcode handlers stay small and deterministic

## Testing Pattern

```cpp
TEST_CASE(op_lda_immediate) {
    Bus bus; Cpu6502 cpu(bus);
    bus.write(0x0200, 0xA9); bus.write(0x0201, 0x42);
    cpu.reset(0x0200);
    cpu.step();
    REQUIRE(cpu.a() == 0x42);
}
```

Cover flags, page crossings, branch behavior, and cycle totals for every opcode.

## Gotchas

- `cpu.reset()` reads PC from the reset vector at `$FFFC`. Tests pass a start address: `cpu.reset(0x0200)`; the nestest entry is `0xC000`.
- Do not commit build artifacts — `build/` is gitignored.
- Do not commit copyrighted ROMs; document local test ROM paths in comments instead.

## Commits

Conventional commits format: `feat(cpu): implement ADC`, `fix(cpu): clear Break flag in PLP`.
