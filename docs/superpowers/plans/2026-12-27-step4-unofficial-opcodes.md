# Step 4: Unofficial Opcodes and Full nestest Validation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement the 76 unofficial opcodes nestest uses, so the full 8,991-record trace matches.

**Architecture:** New handlers go in `src/cpu_unofficial.cpp` as member templates over addressing mode and operation. `Cpu6502::build_table()` registers them through one static function, reusing the existing addressing modes and ALU helpers.

**Tech Stack:** C++20, CMake, the in-repo test harness. No external dependencies.

**Spec:** `docs/superpowers/specs/2026-12-27-step4-unofficial-opcodes-design.md`

## Global Constraints

- No external dependencies.
- Use `u8`, `u16`, `u64` from `include/types.h`, never raw `uint8_t` and friends.
- 4-space indent, braces on the same line; `PascalCase` types, `snake_case` functions and variables.
- Cover flags, page crossings and cycle totals for every opcode group.
- Do not commit ROMs or logs. Local copies go in `roms/`, which is gitignored.
- Commits use Conventional Commits, for example `feat(cpu): implement LAX and SAX`.
- The 29 opcodes outside the trace must stay unsupported.

## Review Focus

- RRA and ISC must feed the carry from the first half into the add or subtract (Task 3).
- `(zp),Y` with the pointer at `$FF` must take its high byte from `$00` (Task 3).
- Read-modify-write at `abs,X` across a page still costs exactly 7 cycles (Task 3).
- Read-modify-write on PRG ROM must leave ROM unchanged and still update A and flags (Task 3).
- Opcodes outside the trace, such as `$02` and `$82`, must still be rejected (Task 1).

## Test conventions

All new tests go in `tests/test_cpu_unofficial.cpp`. Add this helper there in Task 1:

```cpp
// Writes `code` at $0200 and resets the CPU to it.
void load_program(Bus& bus, Cpu6502& cpu, const std::vector<u8>& code) {
    bus.load(code, 0x0200);
    cpu.reset(0x0200);
}
```

The build-and-test command for every task is `cmake --build build --target check`.
It passes when the last line of the test output reads `Failures: 0`.

---

### Task 1: Unofficial NOPs and SBC `$EB`

**Files:**
- Create: `src/cpu_unofficial.cpp`, `tests/test_cpu_unofficial.cpp`
- Modify: `include/cpu.h`, `src/cpu.cpp` (`build_table`), `CMakeLists.txt`, `tests/test_cartridge.cpp:133`

**Interfaces:**
- Produces, as private members of `Cpu6502`:
  - `static void add_unofficial_opcodes(std::array<Instruction, 256>& table);`, called by `build_table()` just before `return t;`
  - `u8 op_nop_implied();`, which returns 0
  - `template <AddressingResult (Cpu6502::*Mode)()> u8 op_nop_read();`, which returns `page_crossed`

- [ ] **Step 1: Write the failing tests**

```cpp
TEST_CASE(test_unofficial_nops_consume_operands_and_cycles) {
    struct Case { u8 opcode; u16 length; u64 cycles; };
    const Case cases[] = {
        {0x1A, 1, 2}, {0x3A, 1, 2}, {0x5A, 1, 2}, {0x7A, 1, 2}, {0xDA, 1, 2}, {0xFA, 1, 2},
        {0x80, 2, 2},
        {0x04, 2, 3}, {0x44, 2, 3}, {0x64, 2, 3},
        {0x14, 2, 4}, {0x34, 2, 4}, {0x54, 2, 4}, {0x74, 2, 4}, {0xD4, 2, 4}, {0xF4, 2, 4},
        {0x0C, 3, 4},
        {0x1C, 3, 4}, {0x3C, 3, 4}, {0x5C, 3, 4}, {0x7C, 3, 4}, {0xDC, 3, 4}, {0xFC, 3, 4},
    };
    for (const auto& c : cases) {
        Bus bus; Cpu6502 cpu(bus);
        load_program(bus, cpu, {c.opcode, 0x00, 0x03});
        REQUIRE(Cpu6502::supports_opcode(c.opcode));
        cpu.step();
        REQUIRE(cpu.pc() == 0x0200 + c.length);
        REQUIRE(cpu.cycles() == c.cycles);
        REQUIRE(cpu.a() == 0);
        REQUIRE(cpu.status() == 0x24);
    }
}

TEST_CASE(test_unofficial_nop_absolute_x_adds_page_cross_cycle) {
    Bus bus; Cpu6502 cpu(bus);
    load_program(bus, cpu, {0xA2, 0x01, 0x1C, 0xFF, 0x02});  // LDX #1; NOP $02FF,X
    cpu.step(); cpu.step();
    REQUIRE(cpu.cycles() == 2 + 5);
}

TEST_CASE(test_unofficial_sbc_eb_matches_sbc_immediate) {
    Bus bus; Cpu6502 cpu(bus);
    load_program(bus, cpu, {0xA9, 0x10, 0x38, 0xEB, 0x01});  // LDA #$10; SEC; SBC #1
    cpu.step(); cpu.step(); cpu.step();
    REQUIRE(cpu.a() == 0x0F);
    REQUIRE(cpu.flag(StatusFlag::Carry));
    REQUIRE(cpu.cycles() == 6);
}

TEST_CASE(test_opcodes_outside_nestest_stay_unsupported) {
    for (const u8 opcode : {0x02, 0x0B, 0x4B, 0x6B, 0x82, 0x89, 0x8B, 0x9C, 0xAB, 0xBB, 0xCB, 0xF2}) {
        REQUIRE(!Cpu6502::supports_opcode(opcode));
    }
}
```

- [ ] **Step 2: Add the new files to CMake and confirm the tests fail**

Add `src/cpu_unofficial.cpp` to `nes_core` and `tests/test_cpu_unofficial.cpp` to `cpu_tests`. The source file can be empty for now apart from `#include "cpu.h"`.

Run: `cmake -S . -B build && cmake --build build --target check`
Expected: the first three new tests FAIL; `test_opcodes_outside_nestest_stay_unsupported` passes.

- [ ] **Step 3: Implement the handlers and table entries**

Register the 23 NOPs with the cycle counts in the test table. `$1A`-style entries use `op_nop_implied`, not `op_nop`: `supports_opcode` treats `op_nop` as unimplemented. All others use `op_nop_read` with `immediate`, `zero_page`, `zero_page_x`, `absolute` or `absolute_x`. Register `$EB` as `{"SBC IMM", 2, &Cpu6502::op_sbc_imm}`.

- [ ] **Step 4: Update the old assertion**

`tests/test_cartridge.cpp:133` asserts `!Cpu6502::supports_opcode(0x1A)`. Change it to `!Cpu6502::supports_opcode(0x82)`.

- [ ] **Step 5: Run the tests**

Run: `cmake --build build --target check`
Expected: `Failures: 0`

- [ ] **Step 6: Commit**

```bash
git add CMakeLists.txt include/cpu.h src/cpu.cpp src/cpu_unofficial.cpp tests/test_cpu_unofficial.cpp tests/test_cartridge.cpp
git commit -m "feat(cpu): implement unofficial NOPs and SBC \$EB"
```

---

### Task 2: LAX and SAX

**Files:**
- Modify: `include/cpu.h`, `src/cpu_unofficial.cpp`, `tests/test_cpu_unofficial.cpp`

**Interfaces:**
- Consumes: `add_unofficial_opcodes`, `load_program`
- Produces:
  - `template <AddressingResult (Cpu6502::*Mode)()> u8 op_lax();`, which returns `page_crossed`
  - `template <AddressingResult (Cpu6502::*Mode)()> u8 op_sax();`, which returns 0

| Mode | LAX opcode (cycles) | SAX opcode (cycles) |
|------|---------------------|---------------------|
| `(zp,X)` | `A3` (6) | `83` (6) |
| `zp` | `A7` (3) | `87` (3) |
| `abs` | `AF` (4) | `8F` (4) |
| `(zp),Y` | `B3` (5, +1 on page cross) | — |
| `zp,Y` | `B7` (4) | `97` (4) |
| `abs,Y` | `BF` (4, +1 on page cross) | — |

- [ ] **Step 1: Write the failing tests**

- `test_lax_loads_a_and_x_and_sets_flags`: with `$0010 = $80`, run `A7 10`. Require `a() == 0x80`, `x() == 0x80`, Negative set, Zero clear, `cycles() == 3`.
- `test_lax_indirect_y_adds_page_cross_cycle`: pointer at `$10` is `$02FF`, `$0300 = $00`, run `A0 01 B3 10` (LDY #1; LAX). Require `a() == 0`, `x() == 0`, Zero set, `cycles() == 2 + 6`.
- `test_sax_stores_a_and_x_without_changing_flags`: run `A9 F0 A2 0F 87 10`, having first written `$FF` to `$0010`. Require `bus.read(0x0010) == 0x00`, Zero clear, Negative clear, `cycles() == 2 + 2 + 3`.
- `test_lax_sax_opcodes_report_cycles`: table-driven over all ten opcodes above with operand bytes `00 03`, X = Y = 0; require each is supported and `cycles()` equals the table value.

- [ ] **Step 2: Run the tests to verify they fail**

Run: `cmake --build build --target check`
Expected: the four new tests FAIL.

- [ ] **Step 3: Implement `op_lax` and `op_sax` and register the ten opcodes**

`page_crossed` is already false for the non-indexed modes, so `op_lax` can return it for every mode.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `cmake --build build --target check`
Expected: `Failures: 0`

- [ ] **Step 5: Commit**

```bash
git add include/cpu.h src/cpu_unofficial.cpp tests/test_cpu_unofficial.cpp
git commit -m "feat(cpu): implement LAX and SAX"
```

---

### Task 3: SLO, RLA, SRE, RRA, DCP and ISC

**Files:**
- Modify: `include/cpu.h`, `src/cpu_unofficial.cpp`, `tests/test_cpu_unofficial.cpp`

**Interfaces:**
- Consumes: `do_asl`, `do_rol`, `do_lsr`, `do_ror`, `u8 adc(u8)`, `compare(u8 reg, u8 value)`, `update_zn(u8)`
- Produces:
  - `u8 do_slo(u8 v);`, `do_rla`, `do_sre`, `do_rra`, `do_dcp`, `do_isc`, each taking the memory value, updating A and flags, and returning the new memory value
  - `template <AddressingResult (Cpu6502::*Mode)(), u8 (Cpu6502::*Op)(u8)> u8 op_rmw();`, which reads, applies `Op`, writes, and returns 0

| Op | `(zp,X)` | `zp` | `abs` | `(zp),Y` | `zp,X` | `abs,Y` | `abs,X` |
|----|----|----|----|----|----|----|----|
| SLO | 03 | 07 | 0F | 13 | 17 | 1B | 1F |
| RLA | 23 | 27 | 2F | 33 | 37 | 3B | 3F |
| SRE | 43 | 47 | 4F | 53 | 57 | 5B | 5F |
| RRA | 63 | 67 | 6F | 73 | 77 | 7B | 7F |
| DCP | C3 | C7 | CF | D3 | D7 | DB | DF |
| ISC | E3 | E7 | EF | F3 | F7 | FB | FF |
| Cycles | 8 | 5 | 6 | 8 | 6 | 7 | 7 |

No mode takes a page-cross penalty.

- [ ] **Step 1: Write the failing tests**

One test per operation, each on zero page `$10` with `cycles()` checked (`LDA #` and `SEC` cost 2 each):

| Test | `$10` before | Setup | Instruction | `$10` after | A after | Flags after |
|------|------|-------|-------------|------|------|------|
| `test_slo` | `81` | `LDA #$01` | `07 10` | `02` | `03` | C set, Z clear, N clear |
| `test_rla_uses_incoming_carry` | `80` | `LDA #$FF`, `SEC` | `27 10` | `01` | `01` | C set |
| `test_sre` | `03` | `LDA #$01` | `47 10` | `01` | `00` | C set, Z set |
| `test_rra_feeds_rotate_carry_into_add` | `03` | `LDA #$10` | `67 10` | `01` | `12` | C clear |
| `test_dcp` | `41` | `LDA #$40` | `C7 10` | `40` | `40` | C set, Z set |
| `test_isc` | `0F` | `LDA #$20`, `SEC` | `E7 10` | `10` | `10` | C set |

Then these edge cases:

- `test_rmw_opcodes_report_cycles`: table-driven over all 42 opcodes with operand bytes `00 03`, X = Y = 0; require each is supported and `cycles()` equals the column value.
- `test_rmw_indirect_y_pointer_wraps_in_zero_page`: `$00FF = $00`, `$0000 = $03`, `$0300 = $01`, run `13 FF`. Require `bus.read(0x0300) == 0x02` and `cycles() == 8`.
- `test_rmw_absolute_x_page_cross_has_no_extra_cycle`: `$0300 = $01`, run `A2 01 1F FF 02`. Require `bus.read(0x0300) == 0x02` and `cycles() == 2 + 7`.
- `test_rmw_on_prg_rom_updates_a_but_not_rom`: build a 16 KiB NROM image as `make_rom` in `tests/test_cartridge.cpp` does, with `data[16] = 0x81`. Insert it, write `0F 00 80` (SLO `$8000`) at `$0200`, and reset to `$0200`. Require `bus.read(0x8000) == 0x81`, `a() == 0x02` and Carry set.

- [ ] **Step 2: Run the tests to verify they fail**

Run: `cmake --build build --target check`
Expected: the ten new tests FAIL.

- [ ] **Step 3: Implement the six operations and `op_rmw`, and register the 42 opcodes**

Compose the existing helpers, for example `do_rra` rotates with `do_ror` and then calls `adc` on the result. ISC subtracts by calling `adc` on the incremented value XOR `$FF`.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `cmake --build build --target check`
Expected: `Failures: 0`

- [ ] **Step 5: Commit**

```bash
git add include/cpu.h src/cpu_unofficial.cpp tests/test_cpu_unofficial.cpp
git commit -m "feat(cpu): implement unofficial read-modify-write opcodes"
```

---

### Task 4: Full-trace check and documentation

**Files:**
- Modify: `src/main.cpp`, `README.md`, `AGENTS.md`, `CLAUDE.md`

**Interfaces:**
- Consumes: `validate_trace`, `Bus::read`
- Produces: the `--nestest` success output gains a second line, `Result bytes: $02=XX $03=XX`, in two-digit uppercase hex.

- [ ] **Step 1: Print the result bytes after a successful validation**

The trace does not compare memory. nestest records failures in `$0002` and `$0003`, so zeros there confirm the memory writes.

- [ ] **Step 2: Run the full trace**

```bash
mkdir -p roms
curl -o roms/nestest.nes https://raw.githubusercontent.com/christopherpow/nes-test-roms/master/other/nestest.nes
curl -o roms/nestest.log https://raw.githubusercontent.com/christopherpow/nes-test-roms/master/other/nestest.log
cmake --build build && ./build/nes_emulator --nestest roms/nestest.nes roms/nestest.log
```

Expected: exit code 0, `Matched 8991 instruction(s) (end of supplied log)`, and `Result bytes: $02=00 $03=00`.

If it stops early, use superpowers:systematic-debugging on the reported line.

- [ ] **Step 3: Update the documentation**

- `README.md`: list the unofficial opcode groups under CPU coverage; say the full log now validates and remove the "not yet expected" wording; replace "Next steps" with the spec's roadmap.
- `AGENTS.md` and `CLAUDE.md`: add `cartridge`, `validation` and `cpu_unofficial` files to the structure sections.

- [ ] **Step 4: Run the tests and confirm no ROM is staged**

Run: `cmake --build build --target check && git status --short`
Expected: `Failures: 0`, and nothing under `roms/` listed.

- [ ] **Step 5: Commit**

```bash
git add src/main.cpp README.md AGENTS.md CLAUDE.md
git commit -m "docs: record full nestest validation"
```
