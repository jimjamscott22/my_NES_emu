#include "bus.h"
#include "cpu.h"
#include "test_framework.h"

#include <stdexcept>
#include <string>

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
