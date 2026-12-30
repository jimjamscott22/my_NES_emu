#include "console.h"

#include <utility>

namespace {
constexpr u8 kDotsPerCpuCycle = 3;
}

Console::Console() {
    bus_.attach_ppu(ppu_port_);
}

void Console::insert_cartridge(Cartridge cartridge) {
    bus_.insert_cartridge(std::move(cartridge));
    ppu_.connect_cartridge(bus_.cartridge());
}

void Console::reset() {
    ppu_.reset();
    cpu_.reset();
    // The CPU's counter leaves these out, but the PPU has been running.
    clock_ppu(Cpu6502::kResetCycles);
}

void Console::reset(u16 start_address) {
    ppu_.reset();
    cpu_.reset(start_address);
    clock_ppu(Cpu6502::kResetCycles);
}

void Console::step() {
    step_start_ = cpu_.cycles();
    step_clocked_ = 0;
    stepping_ = true;
    try {
        cpu_.step();
    } catch (...) {
        stepping_ = false;
        throw;
    }
    stepping_ = false;
    clock_ppu(cpu_.cycles() - step_start_ - step_clocked_);
    if (ppu_.take_nmi()) {
        cpu_.trigger_nmi();
    }
}

void Console::clock_ppu(u64 cpu_cycles) {
    for (u64 dot = 0; dot < cpu_cycles * kDotsPerCpuCycle; ++dot) {
        ppu_.tick();
    }
}

void Console::catch_up() {
    const u64 spent = stepping_ ? cpu_.cycles() - step_start_ : 0;
    if (spent > step_clocked_ + 1) {
        clock_ppu(spent - 1 - step_clocked_);
        step_clocked_ = spent - 1;
    }
}

u8 Console::PpuPort::cpu_read(u16 reg) {
    console_.catch_up();
    return console_.ppu_.cpu_read(reg);
}

u8 Console::PpuPort::cpu_peek(u16 reg) const {
    return console_.ppu_.cpu_peek(reg);
}

void Console::PpuPort::cpu_write(u16 reg, u8 data) {
    console_.catch_up();
    console_.ppu_.cpu_write(reg, data);
}
