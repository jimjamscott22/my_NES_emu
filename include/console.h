#pragma once

#include "bus.h"
#include "cartridge.h"
#include "cpu.h"
#include "ppu.h"
#include "types.h"

// The CPU, PPU and bus wired together: clocks the PPU from the CPU and carries
// its NMI back. A register access first runs the PPU up to the instruction's
// last cycle, which is when most instructions touch memory.
class Console {
public:
    Console();
    // The parts point at each other.
    Console(const Console&) = delete;
    Console& operator=(const Console&) = delete;

    // Clears RAM; call reset() afterwards.
    void insert_cartridge(Cartridge cartridge);
    // Power-on, starting at the reset vector or at a given address.
    void reset();
    void reset(u16 start_address);
    // One Cpu6502::step(), with three PPU dots for every cycle it takes.
    void step();

    Bus& bus() { return bus_; }
    Cpu6502& cpu() { return cpu_; }
    Ppu& ppu() { return ppu_; }

private:
    // What the bus sees at $2000-$3FFF: the PPU, caught up before each access.
    class PpuPort : public IoDevice {
    public:
        explicit PpuPort(Console& console) : console_(console) {}
        u8 cpu_read(u16 reg) override;
        u8 cpu_peek(u16 reg) const override;
        void cpu_write(u16 reg, u8 data) override;

    private:
        Console& console_;
    };

    void clock_ppu(u64 cpu_cycles);
    // Within a step, runs the PPU up to the start of the instruction's last cycle.
    void catch_up();

    Bus bus_;
    Ppu ppu_;
    PpuPort ppu_port_{*this};
    Cpu6502 cpu_{bus_};
    bool stepping_{false};
    u64 step_start_{0};    // cpu_.cycles() when the current step began
    u64 step_clocked_{0};  // cycles of it the PPU has already run
};
