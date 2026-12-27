// Unofficial (undocumented) 6502 opcodes, limited to those nestest exercises.

#include "cpu.h"

#include "bus.h"

// Distinct from op_nop, which supports_opcode() treats as unimplemented.
u8 Cpu6502::op_nop_implied() { return 0; }

// NOPs with an operand still read it; absolute,X pays the page-cross cycle.
template <AddressingResult (Cpu6502::*Mode)()>
u8 Cpu6502::op_nop_read() {
    return (this->*Mode)().page_crossed;
}

// page_crossed is false for the non-indexed modes, so it can always be returned.
template <AddressingResult (Cpu6502::*Mode)()>
u8 Cpu6502::op_lax() {
    const auto r = (this->*Mode)();
    a_ = x_ = r.value;
    update_zn(a_);
    return r.page_crossed;
}

template <AddressingResult (Cpu6502::*Mode)()>
u8 Cpu6502::op_sax() {
    bus_->write((this->*Mode)().addr, a_ & x_);
    return 0;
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

    // LAX
    t[0xA3] = {"LAX (ZP,X)", 6, &Cpu6502::op_lax<&Cpu6502::indexed_indirect>};
    t[0xA7] = {"LAX ZP",     3, &Cpu6502::op_lax<&Cpu6502::zero_page>};
    t[0xAF] = {"LAX ABS",    4, &Cpu6502::op_lax<&Cpu6502::absolute>};
    t[0xB3] = {"LAX (ZP),Y", 5, &Cpu6502::op_lax<&Cpu6502::indirect_indexed>};
    t[0xB7] = {"LAX ZP,Y",   4, &Cpu6502::op_lax<&Cpu6502::zero_page_y>};
    t[0xBF] = {"LAX ABS,Y",  4, &Cpu6502::op_lax<&Cpu6502::absolute_y>};

    // SAX
    t[0x83] = {"SAX (ZP,X)", 6, &Cpu6502::op_sax<&Cpu6502::indexed_indirect>};
    t[0x87] = {"SAX ZP",     3, &Cpu6502::op_sax<&Cpu6502::zero_page>};
    t[0x8F] = {"SAX ABS",    4, &Cpu6502::op_sax<&Cpu6502::absolute>};
    t[0x97] = {"SAX ZP,Y",   4, &Cpu6502::op_sax<&Cpu6502::zero_page_y>};
}
