#include "bus.h"
#include "cpu.h"
#include "test_framework.h"

#include <stdexcept>
#include <string>
#include <vector>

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

TEST_CASE(test_reset_loads_pc_from_reset_vector) {
    Bus bus; Cpu6502 cpu(bus);
    bus.write(0xFFFC, 0x34); bus.write(0xFFFD, 0x12);
    cpu.reset();
    REQUIRE(cpu.pc() == 0x1234);
    REQUIRE(cpu.sp() == 0xFD);
    REQUIRE(cpu.status() == 0x24);
    REQUIRE(cpu.cycles() == 0);
}

TEST_CASE(test_reset_vector_comes_from_cartridge) {
    std::vector<u8> rom(16 + 0x4000, 0);
    rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1A;
    rom[4] = 1;
    rom[16 + 0x3FFC] = 0x00;
    rom[16 + 0x3FFD] = 0xC0;
    Bus bus;
    bus.insert_cartridge(Cartridge::from_ines(rom));
    Cpu6502 cpu(bus);
    cpu.reset();
    REQUIRE(cpu.pc() == 0xC000);
}

namespace {
// $0200 holds `code`; NMI handler at $0300 and IRQ handler at $0400 are each RTI.
void load_with_vectors(Bus& bus, Cpu6502& cpu, const std::vector<u8>& code) {
    bus.load(code, 0x0200);
    bus.write(0x0300, 0x40); bus.write(0x0400, 0x40);
    bus.write(0xFFFA, 0x00); bus.write(0xFFFB, 0x03);
    bus.write(0xFFFE, 0x00); bus.write(0xFFFF, 0x04);
    cpu.reset(0x0200);
}
}

TEST_CASE(test_nmi_is_taken_once_before_the_next_instruction) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0xEA, 0xEA});
    cpu.step();
    cpu.trigger_nmi();
    cpu.step();
    REQUIRE(cpu.pc() == 0x0300);
    REQUIRE(cpu.cycles() == 9);
    REQUIRE(cpu.sp() == 0xFA);
    REQUIRE(bus.read(0x01FD) == 0x02);
    REQUIRE(bus.read(0x01FC) == 0x01);
    REQUIRE(bus.read(0x01FB) == 0x24);
    cpu.step();  // RTI
    cpu.step();  // NOP, not another NMI
    REQUIRE(cpu.pc() == 0x0202);
}

TEST_CASE(test_irq_is_masked_until_cli) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0x58, 0xEA});
    cpu.set_irq_line(true);
    cpu.step();
    REQUIRE(cpu.pc() == 0x0201);
    cpu.step();
    REQUIRE(cpu.pc() == 0x0400);
    REQUIRE(cpu.cycles() == 9);
    REQUIRE(bus.read(0x01FB) == 0x20);
    REQUIRE(cpu.flag(StatusFlag::InterruptDisable));
}

TEST_CASE(test_held_irq_fires_again_after_rti) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0x58, 0xEA});
    cpu.set_irq_line(true);
    cpu.step(); cpu.step();
    cpu.step();  // RTI: the handler is not re-entered first
    REQUIRE(cpu.pc() == 0x0201);
    REQUIRE(!cpu.flag(StatusFlag::InterruptDisable));
    cpu.step();
    REQUIRE(cpu.pc() == 0x0400);
}

TEST_CASE(test_released_irq_is_not_taken) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0x58, 0xEA});
    cpu.set_irq_line(true);
    cpu.set_irq_line(false);
    cpu.step(); cpu.step();
    REQUIRE(cpu.pc() == 0x0202);
}

TEST_CASE(test_nmi_wins_over_irq_and_irq_follows) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0x58, 0xEA});
    cpu.step();
    cpu.set_irq_line(true);
    cpu.trigger_nmi();
    cpu.step();
    REQUIRE(cpu.pc() == 0x0300);
    cpu.step();
    REQUIRE(cpu.pc() == 0x0201);
    cpu.step();
    REQUIRE(cpu.pc() == 0x0400);
}

TEST_CASE(test_nmi_ignores_interrupt_disable) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0xEA});
    REQUIRE(cpu.flag(StatusFlag::InterruptDisable));
    cpu.trigger_nmi();
    cpu.step();
    REQUIRE(cpu.pc() == 0x0300);
}

TEST_CASE(test_interrupt_stack_wraps_within_page_one) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0xA2, 0x01, 0x9A});  // LDX #1; TXS
    cpu.step(); cpu.step();
    cpu.trigger_nmi();
    cpu.step();
    REQUIRE(bus.read(0x0101) == 0x02);
    REQUIRE(bus.read(0x0100) == 0x03);
    REQUIRE(bus.read(0x01FF) == 0x24);
    REQUIRE(cpu.sp() == 0xFE);
}

TEST_CASE(test_nmi_is_taken_when_pc_is_on_unsupported_opcode) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0x02});
    cpu.trigger_nmi();
    cpu.step();
    REQUIRE(cpu.pc() == 0x0300);
}

TEST_CASE(test_reset_drops_pending_nmi) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0xEA});
    cpu.trigger_nmi();
    cpu.reset(0x0200);
    cpu.step();
    REQUIRE(cpu.pc() == 0x0201);
}

TEST_CASE(test_brk_still_pushes_break_flag) {
    Bus bus; Cpu6502 cpu(bus);
    load_with_vectors(bus, cpu, {0x00});
    cpu.step();
    REQUIRE(cpu.pc() == 0x0400);
    REQUIRE(cpu.cycles() == 7);
    REQUIRE(bus.read(0x01FD) == 0x02);
    REQUIRE(bus.read(0x01FC) == 0x02);
    REQUIRE(bus.read(0x01FB) == 0x34);
}
