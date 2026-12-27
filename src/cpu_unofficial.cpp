// Unofficial (undocumented) 6502 opcodes, limited to those nestest exercises.

#include "cpu.h"

// Distinct from op_nop, which supports_opcode() treats as unimplemented.
u8 Cpu6502::op_nop_implied() { return 0; }

// NOPs with an operand still read it; absolute,X pays the page-cross cycle.
template <AddressingResult (Cpu6502::*Mode)()>
u8 Cpu6502::op_nop_read() {
    return (this->*Mode)().page_crossed;
}

void Cpu6502::add_unofficial_opcodes(std::array<Instruction, 256>& t) {
    for (const u8 opcode : {0x1A, 0x3A, 0x5A, 0x7A, 0xDA, 0xFA}) {
        t[opcode] = {"NOP", 2, &Cpu6502::op_nop_implied};
    }
    t[0x80] = {"NOP IMM", 2, &Cpu6502::op_nop_read<&Cpu6502::immediate>};
    for (const u8 opcode : {0x04, 0x44, 0x64}) {
        t[opcode] = {"NOP ZP", 3, &Cpu6502::op_nop_read<&Cpu6502::zero_page>};
    }
    for (const u8 opcode : {0x14, 0x34, 0x54, 0x74, 0xD4, 0xF4}) {
        t[opcode] = {"NOP ZP,X", 4, &Cpu6502::op_nop_read<&Cpu6502::zero_page_x>};
    }
    t[0x0C] = {"NOP ABS", 4, &Cpu6502::op_nop_read<&Cpu6502::absolute>};
    for (const u8 opcode : {0x1C, 0x3C, 0x5C, 0x7C, 0xDC, 0xFC}) {
        t[opcode] = {"NOP ABS,X", 4, &Cpu6502::op_nop_read<&Cpu6502::absolute_x>};
    }

    t[0xEB] = {"SBC IMM", 2, &Cpu6502::op_sbc_imm};
}
