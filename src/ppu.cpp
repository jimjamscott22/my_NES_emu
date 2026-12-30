#include "ppu.h"

#include "cartridge.h"

namespace {
constexpr u16 kDotsPerScanline = 341;
constexpr u16 kScanlinesPerFrame = 262;
constexpr u16 kVblankScanline = 241;
constexpr u16 kPreRenderScanline = 261;

constexpr u8 kCtrlIncrement32 = 0x04;
constexpr u8 kCtrlNmiEnable = 0x80;
constexpr u8 kMaskGreyscale = 0x01;
constexpr u8 kMaskRendering = 0x18;  // background or sprites
constexpr u8 kStatusVblank = 0x80;

constexpr u16 kVramMask = 0x3FFF;
constexpr u16 kNametables = 0x2000;
constexpr u16 kPalette = 0x3F00;

enum Register : u16 {
    PpuCtrl, PpuMask, PpuStatus, OamAddr, OamData, PpuScroll, PpuAddr, PpuData
};
}

Ppu::Ppu() = default;

void Ppu::reset() {
    Cartridge* cartridge = cartridge_;
    *this = Ppu{};
    cartridge_ = cartridge;
}

void Ppu::connect_cartridge(Cartridge* cartridge) {
    cartridge_ = cartridge;
}

u8 Ppu::cpu_peek(u16 reg) const {
    switch (reg & 0x07) {
    case PpuStatus:
        return static_cast<u8>(status_ | (bus_latch_ & 0x1F));
    case OamData:
        // Bits 2-4 of each sprite's attribute byte do not exist.
        return (oam_addr_ & 0x03) == 2 ? static_cast<u8>(oam_[oam_addr_] & 0xE3)
                                       : oam_[oam_addr_];
    case PpuData: {
        const u16 addr = v_ & kVramMask;
        if (addr >= kPalette) {
            return static_cast<u8>(palette_read(addr) | (bus_latch_ & 0xC0));
        }
        return read_buffer_;
    }
    default:
        return bus_latch_;  // write-only registers
    }
}

u8 Ppu::cpu_read(u16 reg) {
    const u8 value = cpu_peek(reg);
    switch (reg & 0x07) {
    case PpuStatus:
        status_ &= static_cast<u8>(~kStatusVblank);
        second_write_ = false;
        update_nmi();
        break;
    case PpuData: {
        // The buffer always refills; under the palette it gets the nametable.
        const u16 addr = v_ & kVramMask;
        read_buffer_ = vram_read(addr >= kPalette ? static_cast<u16>(addr - 0x1000) : addr);
        advance_vram_address();
        break;
    }
    default:
        break;
    }
    bus_latch_ = value;
    return value;
}

void Ppu::cpu_write(u16 reg, u8 data) {
    bus_latch_ = data;
    switch (reg & 0x07) {
    case PpuCtrl:
        ctrl_ = data;
        t_ = static_cast<u16>((t_ & ~0x0C00) | ((data & 0x03) << 10));
        update_nmi();
        break;
    case PpuMask:
        mask_ = data;
        break;
    case PpuStatus:
        break;  // read-only
    case OamAddr:
        oam_addr_ = data;
        break;
    case OamData:
        oam_[oam_addr_++] = data;
        break;
    case PpuScroll:
        if (!second_write_) {  // coarse and fine X
            t_ = static_cast<u16>((t_ & ~0x001F) | (data >> 3));
            fine_x_ = data & 0x07;
        } else {  // coarse and fine Y
            t_ = static_cast<u16>((t_ & ~0x73E0) | ((data & 0x07) << 12) |
                                  ((data & 0xF8) << 2));
        }
        second_write_ = !second_write_;
        break;
    case PpuAddr:
        if (!second_write_) {
            t_ = static_cast<u16>((t_ & 0x00FF) | ((data & 0x3F) << 8));
        } else {
            t_ = static_cast<u16>((t_ & 0xFF00) | data);
            v_ = t_;
        }
        second_write_ = !second_write_;
        break;
    case PpuData:
        vram_write(v_ & kVramMask, data);
        advance_vram_address();
        break;
    }
}

void Ppu::tick() {
    // With rendering on, odd frames drop the last dot of the pre-render line.
    const bool skip = scanline_ == kPreRenderScanline && dot_ == kDotsPerScanline - 2 &&
                      (frame_ & 1) != 0 && (mask_ & kMaskRendering) != 0;
    if (skip || dot_ == kDotsPerScanline - 1) {
        dot_ = 0;
        if (++scanline_ == kScanlinesPerFrame) {
            scanline_ = 0;
            ++frame_;
        }
    } else {
        ++dot_;
    }

    if (dot_ != 1) {
        return;
    }
    if (scanline_ == kVblankScanline) {
        status_ |= kStatusVblank;
        update_nmi();
    } else if (scanline_ == kPreRenderScanline) {
        status_ = 0;  // vblank, sprite 0 hit and overflow
        update_nmi();
    }
}

bool Ppu::take_nmi() {
    const bool pending = nmi_pending_;
    nmi_pending_ = false;
    return pending;
}

u8 Ppu::vram_read(u16 addr) const {
    if (addr >= kPalette) {
        return palette_read(addr);
    }
    if (addr >= kNametables) {
        return nametables_[nametable_index(addr)];
    }
    return cartridge_ ? cartridge_->ppu_read(addr) : 0;
}

void Ppu::vram_write(u16 addr, u8 data) {
    if (addr >= kPalette) {
        u16 index = addr & 0x1F;
        if ((index & 0x13) == 0x10) {
            index &= 0x0F;  // $3F10/14/18/1C are $3F00/04/08/0C
        }
        palette_[index] = data & 0x3F;
    } else if (addr >= kNametables) {
        nametables_[nametable_index(addr)] = data;
    } else if (cartridge_) {
        cartridge_->ppu_write(addr, data);
    }
}

u16 Ppu::nametable_index(u16 addr) const {
    const u16 offset = addr & 0x0FFF;  // $3000-$3EFF folds onto $2000-$2EFF
    const u16 table = offset / 0x400;
    u16 bank = table / 2;  // horizontal
    if (cartridge_ && cartridge_->mirroring() == Mirroring::Vertical) {
        bank = table % 2;
    } else if (cartridge_ && cartridge_->mirroring() == Mirroring::FourScreen) {
        bank = table;
    }
    return static_cast<u16>(bank * 0x400 + (offset & 0x3FF));
}

u8 Ppu::palette_read(u16 addr) const {
    u16 index = addr & 0x1F;
    if ((index & 0x13) == 0x10) {
        index &= 0x0F;
    }
    return (mask_ & kMaskGreyscale) != 0 ? static_cast<u8>(palette_[index] & 0x30)
                                         : palette_[index];
}

void Ppu::advance_vram_address() {
    const u16 step = (ctrl_ & kCtrlIncrement32) != 0 ? 32 : 1;
    v_ = static_cast<u16>((v_ + step) & 0x7FFF);
}

void Ppu::update_nmi() {
    const bool output = (status_ & kStatusVblank) != 0 && (ctrl_ & kCtrlNmiEnable) != 0;
    if (output && !nmi_output_) {
        nmi_pending_ = true;
    }
    nmi_output_ = output;
}
