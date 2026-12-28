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
