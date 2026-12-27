#include "bus.h"
#include "cpu.h"
#include "test_framework.h"

#include <vector>

// Unofficial (undocumented) 6502 opcodes, limited to those nestest exercises.

namespace {
// Writes `code` at $0200 and resets the CPU to it.
void load_program(Bus& bus, Cpu6502& cpu, const std::vector<u8>& code) {
    bus.load(code, 0x0200);
    cpu.reset(0x0200);
}
}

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

TEST_CASE(test_lax_loads_a_and_x_and_sets_flags) {
    Bus bus; Cpu6502 cpu(bus);
    bus.write(0x0010, 0x80);
    load_program(bus, cpu, {0xA7, 0x10});  // LAX $10
    cpu.step();
    REQUIRE(cpu.a() == 0x80);
    REQUIRE(cpu.x() == 0x80);
    REQUIRE(cpu.flag(StatusFlag::Negative));
    REQUIRE(!cpu.flag(StatusFlag::Zero));
    REQUIRE(cpu.cycles() == 3);
}

TEST_CASE(test_lax_indirect_y_adds_page_cross_cycle) {
    Bus bus; Cpu6502 cpu(bus);
    bus.write(0x0010, 0xFF); bus.write(0x0011, 0x02);
    bus.write(0x0300, 0x00);
    load_program(bus, cpu, {0xA0, 0x01, 0xB3, 0x10});  // LDY #1; LAX ($10),Y
    cpu.step(); cpu.step();
    REQUIRE(cpu.a() == 0x00);
    REQUIRE(cpu.x() == 0x00);
    REQUIRE(cpu.flag(StatusFlag::Zero));
    REQUIRE(cpu.cycles() == 2 + 6);
}

TEST_CASE(test_sax_stores_a_and_x_without_changing_flags) {
    Bus bus; Cpu6502 cpu(bus);
    bus.write(0x0010, 0xFF);
    load_program(bus, cpu, {0xA9, 0xF0, 0xA2, 0x0F, 0x87, 0x10});  // LDA; LDX; SAX $10
    cpu.step(); cpu.step(); cpu.step();
    REQUIRE(bus.read(0x0010) == 0x00);
    REQUIRE(!cpu.flag(StatusFlag::Zero));
    REQUIRE(!cpu.flag(StatusFlag::Negative));
    REQUIRE(cpu.cycles() == 2 + 2 + 3);
}

TEST_CASE(test_lax_sax_opcodes_report_cycles) {
    struct Case { u8 opcode; u64 cycles; };
    const Case cases[] = {
        {0xA3, 6}, {0xA7, 3}, {0xAF, 4}, {0xB3, 5}, {0xB7, 4}, {0xBF, 4},
        {0x83, 6}, {0x87, 3}, {0x8F, 4}, {0x97, 4},
    };
    for (const auto& c : cases) {
        Bus bus; Cpu6502 cpu(bus);
        load_program(bus, cpu, {c.opcode, 0x00, 0x03});
        REQUIRE(Cpu6502::supports_opcode(c.opcode));
        cpu.step();
        REQUIRE(cpu.cycles() == c.cycles);
    }
}
