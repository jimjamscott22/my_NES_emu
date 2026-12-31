#pragma once

#include <array>

#include "io_device.h"
#include "types.h"

class Cartridge;

// NTSC PPU: the CPU-visible registers, VRAM and vblank timing. It draws nothing
// yet, so sprite 0 hit and sprite overflow are never set.
class Ppu : public IoDevice {
public:
    Ppu();

    // Power-on state, at scanline 0, dot 0. The cartridge stays connected.
    void reset();
    // CHR and nametable mirroring come from here. Not owned; may be null.
    void connect_cartridge(Cartridge* cartridge);

    // Registers $2000-$2007 as 0-7.
    u8 cpu_read(u16 reg) override;
    u8 cpu_peek(u16 reg) const override;
    void cpu_write(u16 reg, u8 data) override;

    // Advances one dot; three per CPU cycle.
    void tick();
    // True once after the NMI output rose, however often it rose since.
    bool take_nmi();

    u16 scanline() const { return scanline_; }
    u16 dot() const { return dot_; }
    u64 frame() const { return frame_; }
    u16 vram_address() const { return v_; }
    u16 temp_address() const { return t_; }
    u8 fine_x() const { return fine_x_; }

private:
    u8 vram_read(u16 addr) const;
    void vram_write(u16 addr, u8 data);
    u16 nametable_index(u16 addr) const;
    u8 palette_read(u16 addr) const;
    void advance_vram_address();
    void update_nmi();

    Cartridge* cartridge_{nullptr};
    std::array<u8, 0x1000> nametables_{};  // 2 KiB, or 4 KiB with four-screen
    std::array<u8, 32> palette_{};
    std::array<u8, 256> oam_{};

    u8 ctrl_{0};
    u8 mask_{0};
    u8 status_{0};       // bits 7-5 of $2002
    u8 bus_latch_{0};    // last value on the PPU's data bus
    u8 oam_addr_{0};
    u8 read_buffer_{0};  // $2007 read delay
    u16 v_{0};           // current VRAM address
    u16 t_{0};           // temporary VRAM address
    u8 fine_x_{0};
    bool second_write_{false};  // shared by $2005 and $2006

    u16 scanline_{0};
    u16 dot_{0};
    u64 frame_{0};
    bool nmi_output_{false};
    bool nmi_pending_{false};
};
