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

template <EffectiveAddress (Cpu6502::*Mode)()>
u8 Cpu6502::op_sax() {
    bus_->write((this->*Mode)().addr, a_ & x_);
    return 0;
}

u8 Cpu6502::do_slo(u8 v) {
    const u8 result = do_asl(v);
    a_ |= result;
    update_zn(a_);
    return result;
}

u8 Cpu6502::do_rla(u8 v) {
    const u8 result = do_rol(v);
    a_ &= result;
    update_zn(a_);
    return result;
}

u8 Cpu6502::do_sre(u8 v) {
    const u8 result = do_lsr(v);
    a_ ^= result;
    update_zn(a_);
    return result;
}

u8 Cpu6502::do_rra(u8 v) {
    const u8 result = do_ror(v);
    adc(result);  // uses the carry the rotate just produced
    return result;
}

u8 Cpu6502::do_dcp(u8 v) {
    const u8 result = static_cast<u8>(v - 1);
    compare(a_, result);
    return result;
}

u8 Cpu6502::do_isc(u8 v) {
    const u8 result = static_cast<u8>(v + 1);
    adc(static_cast<u8>(result ^ 0xFF));
    return result;
}

// Cycle cost is fixed: no page-cross penalty, as for the official RMW opcodes.
template <AddressingResult (Cpu6502::*Mode)(), u8 (Cpu6502::*Op)(u8)>
u8 Cpu6502::op_rmw() {
    const auto r = (this->*Mode)();
    bus_->write(r.addr, (this->*Op)(r.value));
    return 0;
}

template <u8 (Cpu6502::*Op)(u8)>
void Cpu6502::add_rmw(std::array<Instruction, 256>& t, u8 base, const char* name) {
    t[base + 0x03] = {name, 8, &Cpu6502::op_rmw<&Cpu6502::indexed_indirect, Op>};
    t[base + 0x07] = {name, 5, &Cpu6502::op_rmw<&Cpu6502::zero_page, Op>};
    t[base + 0x0F] = {name, 6, &Cpu6502::op_rmw<&Cpu6502::absolute, Op>};
    t[base + 0x13] = {name, 8, &Cpu6502::op_rmw<&Cpu6502::indirect_indexed, Op>};
    t[base + 0x17] = {name, 6, &Cpu6502::op_rmw<&Cpu6502::zero_page_x, Op>};
    t[base + 0x1B] = {name, 7, &Cpu6502::op_rmw<&Cpu6502::absolute_y, Op>};
    t[base + 0x1F] = {name, 7, &Cpu6502::op_rmw<&Cpu6502::absolute_x, Op>};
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
    t[0x83] = {"SAX (ZP,X)", 6, &Cpu6502::op_sax<&Cpu6502::indexed_indirect_addr>};
    t[0x87] = {"SAX ZP",     3, &Cpu6502::op_sax<&Cpu6502::zero_page_addr>};
    t[0x8F] = {"SAX ABS",    4, &Cpu6502::op_sax<&Cpu6502::absolute_addr>};
    t[0x97] = {"SAX ZP,Y",   4, &Cpu6502::op_sax<&Cpu6502::zero_page_y_addr>};

    add_rmw<&Cpu6502::do_slo>(t, 0x00, "SLO");
    add_rmw<&Cpu6502::do_rla>(t, 0x20, "RLA");
    add_rmw<&Cpu6502::do_sre>(t, 0x40, "SRE");
    add_rmw<&Cpu6502::do_rra>(t, 0x60, "RRA");
    add_rmw<&Cpu6502::do_dcp>(t, 0xC0, "DCP");
    add_rmw<&Cpu6502::do_isc>(t, 0xE0, "ISC");
}
