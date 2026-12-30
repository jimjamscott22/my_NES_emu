#pragma once

#include <array>
#include <vector>
#include <optional>

#include "cartridge.h"
#include "io_device.h"

#include "types.h"

// Flat memory for CPU unit tests; inserting a cartridge enables NES RAM mirroring
// and mapper-0 PRG ROM. APU registers, and the PPU's until a device is attached,
// remain placeholders.
class Bus {
public:
    Bus();

    // What the CPU does: may change device state.
    u8 read(u16 addr);
    // The same value without side effects, for tools and tests.
    u8 peek(u16 addr) const;
    void write(u16 addr, u8 data);

    // Convenience helper to load a binary blob (e.g., test program)
    // into memory at the given start address.
    void load(const std::vector<u8>& data, u16 start_addr = 0x8000);

    void reset();
    // Routes $2000-$3FFF to `ppu`, which is not owned and must outlive the bus.
    // With one attached, a write to $4014 also does OAM DMA.
    void attach_ppu(IoDevice& ppu);
    void insert_cartridge(Cartridge cartridge);
    // The inserted cartridge, or null. It lives as long as the bus.
    Cartridge* cartridge() { return cartridge_ ? &*cartridge_ : nullptr; }
    // True once after an OAM DMA, so the CPU can account for the stall.
    bool take_oam_dma();

private:
    // Copies CPU page `page` to the PPU's OAM through its OAMDATA register.
    void oam_dma(u8 page);

    std::array<u8, 0x10000> ram_;
    std::optional<Cartridge> cartridge_;
    IoDevice* ppu_{nullptr};
    bool oam_dma_pending_{false};
};

