# Step 5: Bus and Interrupt Preparation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make the bus and CPU ready for the PPU: side-effect-aware reads, stores that do not read, reset vector, NMI, IRQ, and reported unimplemented opcodes.

**Architecture:** `Bus` gains a side-effect-free `peek` and an `IoDevice` port at `$2000`–`$3FFF`. Addressing modes split into address calculation and operand read, so stores use only the first. `Cpu6502::step()` services interrupts before fetching and throws on unimplemented opcodes.

**Tech Stack:** C++20, CMake, the in-repo test harness. No external dependencies.

**Spec:** `docs/superpowers/specs/2026-12-27-step5-bus-interrupt-prep-design.md`

## Global Constraints

- No external dependencies.
- Use `u8`, `u16`, `u64` from `include/types.h`, never raw `uint8_t` and friends.
- 4-space indent, braces on the same line; `PascalCase` types, `snake_case` functions and variables.
- Instruction cycle counts do not change.
- Do not commit ROMs or logs. Local copies go in `roms/`, which is gitignored.
- Commits use Conventional Commits.

## Review Focus

- An interrupt requested between instructions is taken before the next one, and returns to it (Task 5).
- An IRQ line held asserted does not re-enter its own handler, and fires again after `RTI` (Task 5).
- NMI and IRQ pending together: NMI first, IRQ after its handler returns (Task 5).
- An interrupt with SP near `$00` wraps within page 1 (Task 5).
- An interrupt pending while PC points at an unimplemented opcode is still taken (Task 5).

## Verification used by every task

```sh
cmake -S . -B build
cmake --build build --target check                                   # ends "Failures: 0"
cmake --build build
./build/nes_emulator --nestest roms/nestest.nes roms/nestest.log
```

The last command must print `Matched 8991 instruction(s)` and
`Result bytes: $02=00 $03=00`. If `roms/` is empty, download `nestest.nes` and
`nestest.log` from
`https://raw.githubusercontent.com/christopherpow/nes-test-roms/master/other/`.

---

### Task 1: `peek` and the PPU port

**Files:**
- Create: `include/io_device.h`, `tests/test_bus.cpp`
- Modify: `include/bus.h`, `src/bus.cpp`, `src/validation.cpp` (opcode check), `src/main.cpp` (result bytes), `CMakeLists.txt` (add the test file)

**Interfaces:**
- Produces:
  - `class IoDevice` with pure virtual `u8 cpu_read(u16 reg)`, `u8 cpu_peek(u16 reg) const`, `void cpu_write(u16 reg, u8 data)`, and a virtual destructor
  - `u8 Bus::read(u16 addr)` (no longer `const`), `u8 Bus::peek(u16 addr) const`, `void Bus::attach_ppu(IoDevice& ppu)`
  - `RecordingDevice` in `tests/test_bus.cpp`, derived from `IoDevice`: `u8 value`, `int reads`, `std::vector<std::pair<u16, u8>> writes`; `cpu_read` counts and returns `value`, `cpu_peek` returns `value`

- [ ] **Step 1: Write the failing tests**

```cpp
TEST_CASE(test_bus_routes_ppu_range_to_device_mirrored_every_8_bytes) {
    Bus bus; RecordingDevice ppu; ppu.value = 0x5A;
    bus.attach_ppu(ppu);
    bus.write(0x3FFF, 0x11);
    REQUIRE(bus.read(0x2002) == 0x5A);
    REQUIRE(bus.read(0x200A) == 0x5A);
    REQUIRE(ppu.reads == 2);
    REQUIRE((ppu.writes == std::vector<std::pair<u16, u8>>{{7, 0x11}}));
    bus.write(0x4000, 0x22);
    REQUIRE(ppu.writes.size() == 1);
}

TEST_CASE(test_bus_peek_has_no_side_effects) {
    Bus bus; RecordingDevice ppu; ppu.value = 0x80;
    bus.attach_ppu(ppu);
    bus.write(0x0010, 0x42);
    REQUIRE(bus.peek(0x2002) == 0x80);
    REQUIRE(bus.peek(0x0010) == 0x42);
    REQUIRE(ppu.reads == 0);
    bus.reset();
    REQUIRE(bus.peek(0x2002) == 0x80);  // reset keeps the device
}
```

Add `test_validation_peeks_the_opcode`: with a device whose `value` is `0xEA` and
`cpu.reset(0x2000)`, validate the one-row log
`2000 A:00 X:00 Y:00 P:24 SP:FD CYC:7`. Require a result of 1 and `ppu.reads == 1`
(the CPU's own fetch only).

- [ ] **Step 2: Build and confirm it fails** — `cmake --build build --target check`; expected: compile error, `io_device.h` or `attach_ppu` not found.

- [ ] **Step 3: Implement** the interfaces above. `peek` holds the existing mapping plus the device range (`0x2000 <= addr < 0x4000`, register `addr & 7`); `read` calls `cpu_read` for that range and `peek` otherwise. `validate_trace` and `main` use `peek`.

- [ ] **Step 4: Run the verification block.** Expected: pass.

- [ ] **Step 5: Commit** — `feat(bus): add side-effect-free peek and PPU port`

### Task 2: Stores do not read their target

**Files:**
- Modify: `include/cpu.h`, `src/cpu.cpp`, `src/cpu_unofficial.cpp`
- Test: `tests/test_bus.cpp`

**Interfaces:**
- Consumes: `IoDevice`, `Bus::attach_ppu`, `RecordingDevice`
- Produces:
  - `struct EffectiveAddress { u16 addr; bool page_crossed; };` in `include/cpu.h`
  - private `EffectiveAddress` functions `zero_page_addr`, `zero_page_x_addr`, `zero_page_y_addr`, `absolute_addr`, `absolute_x_addr`, `absolute_y_addr`, `indexed_indirect_addr`, `indirect_indexed_addr`
  - private `AddressingResult read_operand(EffectiveAddress ea)`; each existing mode becomes `return read_operand(..._addr());`
  - `op_sax` takes `template <EffectiveAddress (Cpu6502::*Mode)()>`

- [ ] **Step 1: Write the failing test**

```cpp
TEST_CASE(test_stores_do_not_read_their_target) {
    const std::vector<std::vector<u8>> programs{
        {0x8D, 0x07, 0x20}, {0x9D, 0x07, 0x20}, {0x99, 0x07, 0x20},  // STA abs; abs,X; abs,Y
        {0x81, 0x10}, {0x91, 0x10},                                  // STA (zp,X); (zp),Y
        {0x8E, 0x07, 0x20}, {0x8C, 0x07, 0x20},                      // STX abs; STY abs
        {0x83, 0x10}, {0x8F, 0x07, 0x20},                            // SAX (zp,X); abs
    };
    for (const auto& program : programs) {
        Bus bus; Cpu6502 cpu(bus); RecordingDevice ppu;
        bus.attach_ppu(ppu);
        bus.write(0x0010, 0x07); bus.write(0x0011, 0x20);  // pointer to $2007
        bus.load(program, 0x0200);
        cpu.reset(0x0200);
        cpu.step();
        REQUIRE(ppu.reads == 0);
        REQUIRE(ppu.writes.size() == 1);
        REQUIRE(ppu.writes[0].first == 7);
    }
}
```

- [ ] **Step 2: Run it** — expected: `[FAIL] test_stores_do_not_read_their_target` on `ppu.reads == 0`.

- [ ] **Step 3: Implement** the split, and switch every `op_sta_*`, `op_stx_*`, `op_sty_*` and `op_sax` to the `_addr` functions.

- [ ] **Step 4: Run the verification block.** Expected: pass, with no cycle-total failures.

- [ ] **Step 5: Commit** — `fix(cpu): stop store instructions reading their target`

### Task 3: Report unimplemented opcodes

**Files:**
- Create: `tests/test_interrupts.cpp` (also holds Tasks 4 and 5 tests)
- Modify: `include/cpu.h`, `src/cpu.cpp` (`build_table`, `supports_opcode`, `step`), `src/cpu_unofficial.cpp` (comment on `op_nop_implied`), `CMakeLists.txt`, `README.md` (the "placeholder NOP behavior" paragraph)

**Interfaces:**
- Consumes: `Bus::peek`
- Produces: `step()` throws `std::runtime_error` with the text `Unsupported opcode $02 at $0200`. `op_nop` is removed; unimplemented table entries are `{"???", 0, nullptr}`; `0xEA` uses `op_nop_implied`; `supports_opcode` returns `handler != nullptr`.

- [ ] **Step 1: Write the failing test**

```cpp
TEST_CASE(test_step_rejects_unsupported_opcode_without_changing_state) {
    Bus bus; Cpu6502 cpu(bus);
    bus.write(0x0200, 0x02);
    cpu.reset(0x0200);
    std::string message;
    try { cpu.step(); } catch (const std::runtime_error& error) { message = error.what(); }
    REQUIRE(message == "Unsupported opcode $02 at $0200");
    REQUIRE(cpu.pc() == 0x0200);
    REQUIRE(cpu.cycles() == 0);
    REQUIRE(cpu.sp() == 0xFD);
    REQUIRE(cpu.status() == 0x24);
}
```

- [ ] **Step 2: Run it** — expected: FAIL on `message == ...`.

- [ ] **Step 3: Implement.** Check the opcode with `peek(pc_)` before advancing PC or adding cycles; format the message with `std::ostringstream`, uppercase hex, as `validation.cpp` does.

- [ ] **Step 4: Run the verification block.** Expected: pass.

- [ ] **Step 5: Commit** — `fix(cpu): report unimplemented opcodes instead of running them as NOP`

### Task 4: Reset vector

**Files:**
- Modify: `include/cpu.h`, `src/cpu.cpp`, `CLAUDE.md` (the `cpu.reset()` gotcha)
- Test: `tests/test_interrupts.cpp`

**Interfaces:**
- Produces: `void reset();` (vector at `$FFFC/$FFFD`) and `void reset(u16 start_address);` (no default)

- [ ] **Step 1: Write the failing tests**

```cpp
TEST_CASE(test_reset_loads_pc_from_reset_vector) {
    Bus bus; Cpu6502 cpu(bus);
    bus.write(0xFFFC, 0x34); bus.write(0xFFFD, 0x12);
    cpu.reset();
    REQUIRE(cpu.pc() == 0x1234);
    REQUIRE(cpu.sp() == 0xFD);
    REQUIRE(cpu.status() == 0x24);
    REQUIRE(cpu.cycles() == 0);
}
```

Add `test_reset_vector_comes_from_cartridge`: build a 16 KiB NROM image as
`make_rom` in `tests/test_cartridge.cpp` does, with PRG offsets `0x3FFC = 0x00`
and `0x3FFD = 0xC0`; after `cpu.reset()` require `pc() == 0xC000`.

- [ ] **Step 2: Build and confirm** the first test fails: `reset()` currently goes to `0xC000`.

- [ ] **Step 3: Implement.** `reset()` reads the vector and calls `reset(u16)`. Update the CLAUDE.md gotcha to describe both forms.

- [ ] **Step 4: Run the verification block.** Expected: pass.

- [ ] **Step 5: Commit** — `feat(cpu): start from the reset vector`

### Task 5: NMI and IRQ

**Files:**
- Modify: `include/cpu.h`, `src/cpu.cpp`, `README.md` ("Next steps", coverage), `CLAUDE.md` (add `include/io_device.h` to the architecture table)
- Test: `tests/test_interrupts.cpp`

**Interfaces:**
- Consumes: `reset(u16)`, the throwing `step()`
- Produces:
  - public `void trigger_nmi();`, `void set_irq_line(bool asserted);`
  - private `void service_interrupt(u16 vector, bool from_brk);` which pushes PC and status, sets I and loads PC. It adds no cycles; `step()` adds 7 and `BRK` keeps its table entry.
  - members `bool nmi_pending_`, `bool irq_line_`; both `reset` forms clear only `nmi_pending_`

- [ ] **Step 1: Write the failing tests.** Shared setup:

```cpp
// $0200 holds `code`; NMI handler at $0300 and IRQ handler at $0400 are each RTI.
void load_with_vectors(Bus& bus, Cpu6502& cpu, const std::vector<u8>& code) {
    bus.load(code, 0x0200);
    bus.write(0x0300, 0x40); bus.write(0x0400, 0x40);
    bus.write(0xFFFA, 0x00); bus.write(0xFFFB, 0x03);
    bus.write(0xFFFE, 0x00); bus.write(0xFFFF, 0x04);
    cpu.reset(0x0200);
}
```

| Test | Actions | Required |
|------|---------|----------|
| `test_nmi_is_taken_once_before_the_next_instruction` | code `EA EA`; step, `trigger_nmi()`, step | PC `$0300`, cycles 9, SP `$FA`, `$01FD..$01FB` = `02 01 24`; two more steps reach PC `$0202` (RTI, then `NOP`) |
| `test_irq_is_masked_until_cli` | code `58 EA`; `set_irq_line(true)`, step, step | after step 1 PC `$0201`; after step 2 PC `$0400`, cycles 9, `$01FB` = `20`, I set |
| `test_held_irq_fires_again_after_rti` | continue the above; step, step | after RTI PC `$0201`, I clear; next step PC `$0400` |
| `test_released_irq_is_not_taken` | `set_irq_line(true)` then `false` before `58 EA`; step, step | PC `$0202` |
| `test_nmi_wins_over_irq_and_irq_follows` | code `58 EA`; step, assert IRQ, `trigger_nmi()`, step, step, step | PC `$0300`, then `$0201`, then `$0400` |
| `test_nmi_ignores_interrupt_disable` | code `EA`; `trigger_nmi()`, step | PC `$0300` with I set at entry |
| `test_interrupt_stack_wraps_within_page_one` | code `A2 01 9A`; step, step, `trigger_nmi()`, step | `$0101`, `$0100`, `$01FF` = `02 03 24`; SP `$FE` |
| `test_nmi_is_taken_when_pc_is_on_unsupported_opcode` | code `02`; `trigger_nmi()`, step | no exception, PC `$0300` |
| `test_reset_drops_pending_nmi` | code `EA`; `trigger_nmi()`, `cpu.reset(0x0200)`, step | PC `$0201` |
| `test_brk_still_pushes_break_flag` | code `00`; step | PC `$0400`, cycles 7, `$01FD..$01FB` = `02 02 34` |

In `test_interrupt_stack_wraps_within_page_one`, `LDX #$01` clears Z and N, so the
pushed status is `$24`.

- [ ] **Step 2: Build and confirm** compile errors for `trigger_nmi` and `set_irq_line`.

- [ ] **Step 3: Implement.** At the top of `step()`: NMI if pending (clear the latch), else IRQ if the line is asserted and I is clear; service it, add 7 cycles and return. Move `op_brk`'s push and vector code into `service_interrupt`.

- [ ] **Step 4: Run the verification block.** Expected: pass.

- [ ] **Step 5: Commit** — `feat(cpu): add NMI and IRQ`
