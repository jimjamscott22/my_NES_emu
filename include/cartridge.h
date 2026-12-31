#pragma once

#include <filesystem>
#include <vector>

#include "types.h"

// How the four PPU nametables map onto memory, from the iNES header.
enum class Mirroring : u8 { Horizontal, Vertical, FourScreen };

// Mapper 0 (NROM): PRG ROM for the CPU, CHR ROM or RAM for the PPU.
class Cartridge {
public:
    static Cartridge from_ines(const std::vector<u8>& data);
    static Cartridge load(const std::filesystem::path& path);

    u8 cpu_read(u16 addr) const;
    const std::vector<u8>& chr() const { return chr_; }
    // PPU $0000-$1FFF. Writes to CHR ROM are ignored.
    u8 ppu_read(u16 addr) const;
    void ppu_write(u16 addr, u8 data);
    Mirroring mirroring() const { return mirroring_; }

private:
    std::vector<u8> prg_;
    std::vector<u8> chr_;
    bool chr_is_ram_{false};
    Mirroring mirroring_{Mirroring::Horizontal};
};
