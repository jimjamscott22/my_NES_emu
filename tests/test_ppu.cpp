#include "cartridge.h"
#include "ppu.h"
#include "test_framework.h"

#include <utility>
#include <vector>

namespace {
constexpr u16 kCtrl = 0, kMask = 1, kStatus = 2, kOamAddr = 3, kOamData = 4,
              kScroll = 5, kAddr = 6, kData = 7;
constexpr u32 kFrameDots = 341 * 262;

void set_address(Ppu& ppu, u16 addr) {
    ppu.cpu_read(kStatus);  // clear the write toggle
    ppu.cpu_write(kAddr, static_cast<u8>(addr >> 8));
    ppu.cpu_write(kAddr, static_cast<u8>(addr & 0xFF));
}

void poke(Ppu& ppu, u16 addr, u8 value) {
    set_address(ppu, addr);
    ppu.cpu_write(kData, value);
}

// Reads one VRAM byte the way a program does, discarding the buffered value.
u8 fetch(Ppu& ppu, u16 addr) {
    set_address(ppu, addr);
    const u8 first = ppu.cpu_read(kData);
    return addr >= 0x3F00 ? first : ppu.cpu_read(kData);
}

void run_to(Ppu& ppu, u16 scanline, u16 dot) {
    while (ppu.scanline() != scanline || ppu.dot() != dot) {
        ppu.tick();
    }
}

u32 dots_in_frame(Ppu& ppu) {
    const u64 start = ppu.frame();
    u32 dots = 0;
    while (ppu.frame() == start) {
        ppu.tick();
        ++dots;
    }
    return dots;
}

Cartridge make_cartridge(u8 flags6, u8 chr_banks) {
    std::vector<u8> data(16 + 0x4000 + static_cast<size_t>(chr_banks) * 0x2000, 0);
    data[0] = 'N'; data[1] = 'E'; data[2] = 'S'; data[3] = 0x1A;
    data[4] = 1; data[5] = chr_banks; data[6] = flags6;
    if (chr_banks != 0) {
        data[16 + 0x4000 + 0x0123] = 0x5C;
    }
    return Cartridge::from_ines(data);
}
}

TEST_CASE(test_ppu_write_only_registers_read_back_the_data_bus) {
    Ppu ppu;
    ppu.cpu_write(kMask, 0xA5);
    for (u16 reg : {kCtrl, kMask, kOamAddr, kScroll, kAddr}) {
        REQUIRE(ppu.cpu_read(reg) == 0xA5);
    }
}

TEST_CASE(test_ppu_status_read_returns_flags_and_clears_vblank) {
    Ppu ppu;
    run_to(ppu, 241, 1);
    ppu.cpu_write(kMask, 0x1F);
    REQUIRE(ppu.cpu_read(kStatus) == 0x9F);
    REQUIRE(ppu.cpu_read(kStatus) == 0x1F);
}

TEST_CASE(test_ppu_status_read_clears_the_write_toggle) {
    Ppu ppu;
    ppu.cpu_write(kAddr, 0x3F);  // stray first write
    set_address(ppu, 0x2345);
    REQUIRE(ppu.vram_address() == 0x2345);
}

TEST_CASE(test_ppu_address_takes_effect_on_the_second_write) {
    Ppu ppu;
    ppu.cpu_write(kAddr, 0xE1);  // bits 14 and 15 are dropped
    REQUIRE(ppu.vram_address() == 0);
    ppu.cpu_write(kAddr, 0x08);
    REQUIRE(ppu.vram_address() == 0x2108);
}

TEST_CASE(test_ppu_data_reads_are_buffered) {
    Ppu ppu;
    poke(ppu, 0x2000, 0x11);
    ppu.cpu_write(kData, 0x22);
    set_address(ppu, 0x2000);
    ppu.cpu_read(kData);  // stale buffer
    REQUIRE(ppu.cpu_read(kData) == 0x11);
    REQUIRE(ppu.cpu_read(kData) == 0x22);
}

TEST_CASE(test_ppu_data_access_increments_by_1_or_32) {
    Ppu ppu;
    set_address(ppu, 0x2000);
    ppu.cpu_write(kData, 1);
    REQUIRE(ppu.vram_address() == 0x2001);
    ppu.cpu_read(kData);
    REQUIRE(ppu.vram_address() == 0x2002);
    ppu.cpu_write(kCtrl, 0x04);
    ppu.cpu_write(kData, 2);
    REQUIRE(ppu.vram_address() == 0x2022);
    ppu.cpu_read(kData);
    REQUIRE(ppu.vram_address() == 0x2042);
}

TEST_CASE(test_ppu_palette_reads_are_immediate_and_fill_buffer_from_nametable) {
    Ppu ppu;
    poke(ppu, 0x2F05, 0x77);  // the nametable byte "under" $3F05
    poke(ppu, 0x3F05, 0x2A);
    set_address(ppu, 0x3F05);
    REQUIRE(ppu.cpu_read(kData) == 0x2A);
    set_address(ppu, 0x2000);
    REQUIRE(ppu.cpu_read(kData) == 0x77);  // the buffer the palette read left
}

TEST_CASE(test_ppu_palette_is_six_bits_with_open_bus_above) {
    Ppu ppu;
    poke(ppu, 0x3F01, 0xFF);
    set_address(ppu, 0x3F01);
    ppu.cpu_write(kMask, 0xC0);
    REQUIRE(ppu.cpu_read(kData) == 0xFF);
    set_address(ppu, 0x3F01);
    ppu.cpu_write(kMask, 0x00);
    REQUIRE(ppu.cpu_read(kData) == 0x3F);
}

TEST_CASE(test_ppu_greyscale_masks_palette_reads) {
    Ppu ppu;
    poke(ppu, 0x3F01, 0x2A);
    set_address(ppu, 0x3F01);
    ppu.cpu_write(kMask, 0x01);
    REQUIRE((ppu.cpu_read(kData) & 0x3F) == 0x20);
}

TEST_CASE(test_ppu_palette_mirrors) {
    Ppu ppu;
    for (u16 entry : {0x00, 0x04, 0x08, 0x0C}) {
        poke(ppu, static_cast<u16>(0x3F10 + entry), static_cast<u8>(entry + 1));
        REQUIRE((fetch(ppu, static_cast<u16>(0x3F00 + entry)) & 0x3F) == entry + 1);
    }
    poke(ppu, 0x3F11, 0x15);  // sprite colour 1 is its own cell
    poke(ppu, 0x3F01, 0x16);
    REQUIRE((fetch(ppu, 0x3F11) & 0x3F) == 0x15);
    REQUIRE((fetch(ppu, 0x3FF1) & 0x3F) == 0x15);  // every 32 bytes
}

TEST_CASE(test_ppu_horizontal_mirroring_pairs_top_and_bottom_tables) {
    Cartridge cart = make_cartridge(0x00, 0);
    Ppu ppu;
    ppu.connect_cartridge(&cart);
    poke(ppu, 0x2001, 0x11);
    poke(ppu, 0x2801, 0x22);
    REQUIRE(fetch(ppu, 0x2401) == 0x11);
    REQUIRE(fetch(ppu, 0x2C01) == 0x22);
    REQUIRE(fetch(ppu, 0x3001) == 0x11);  // $3000 mirrors $2000
}

TEST_CASE(test_ppu_vertical_mirroring_pairs_left_and_right_tables) {
    Cartridge cart = make_cartridge(0x01, 0);
    Ppu ppu;
    ppu.connect_cartridge(&cart);
    poke(ppu, 0x2001, 0x11);
    poke(ppu, 0x2401, 0x22);
    REQUIRE(fetch(ppu, 0x2801) == 0x11);
    REQUIRE(fetch(ppu, 0x2C01) == 0x22);
}

TEST_CASE(test_ppu_four_screen_keeps_all_tables_apart) {
    Cartridge cart = make_cartridge(0x08, 0);
    Ppu ppu;
    ppu.connect_cartridge(&cart);
    for (u16 table = 0; table < 4; ++table) {
        poke(ppu, static_cast<u16>(0x2000 + table * 0x400), static_cast<u8>(table + 1));
    }
    for (u16 table = 0; table < 4; ++table) {
        REQUIRE(fetch(ppu, static_cast<u16>(0x2000 + table * 0x400)) == table + 1);
    }
}

TEST_CASE(test_ppu_chr_rom_is_read_only) {
    Cartridge cart = make_cartridge(0x00, 1);
    Ppu ppu;
    ppu.connect_cartridge(&cart);
    poke(ppu, 0x0123, 0x99);
    REQUIRE(fetch(ppu, 0x0123) == 0x5C);
}

TEST_CASE(test_ppu_chr_ram_is_writable) {
    Cartridge cart = make_cartridge(0x00, 0);
    Ppu ppu;
    ppu.connect_cartridge(&cart);
    poke(ppu, 0x1FFF, 0x99);
    REQUIRE(fetch(ppu, 0x1FFF) == 0x99);
}

TEST_CASE(test_ppu_pattern_tables_read_zero_without_a_cartridge) {
    Ppu ppu;
    poke(ppu, 0x0123, 0x99);
    REQUIRE(fetch(ppu, 0x0123) == 0);
}

TEST_CASE(test_ppu_scroll_writes_fill_temp_address_and_fine_x) {
    Ppu ppu;
    ppu.cpu_write(kScroll, 0x7D);  // coarse X 15, fine X 5
    REQUIRE(ppu.temp_address() == 0x000F);
    REQUIRE(ppu.fine_x() == 5);
    ppu.cpu_write(kScroll, 0x5E);  // coarse Y 11, fine Y 6
    REQUIRE(ppu.temp_address() == 0x616F);
    REQUIRE(ppu.fine_x() == 5);
    REQUIRE(ppu.vram_address() == 0);
}

TEST_CASE(test_ppu_ctrl_sets_the_nametable_bits_of_the_temp_address) {
    Ppu ppu;
    ppu.cpu_write(kCtrl, 0x03);
    REQUIRE(ppu.temp_address() == 0x0C00);
    ppu.cpu_write(kCtrl, 0x01);
    REQUIRE(ppu.temp_address() == 0x0400);
}

TEST_CASE(test_ppu_scroll_and_address_share_the_write_toggle) {
    Ppu ppu;
    ppu.cpu_write(kAddr, 0x04);    // first
    ppu.cpu_write(kScroll, 0x5E);  // second: the Y half
    ppu.cpu_write(kScroll, 0x7D);  // first: the X half
    ppu.cpu_write(kAddr, 0xEF);    // second: low byte, then v = t
    REQUIRE(ppu.vram_address() == 0x65EF);
    REQUIRE(ppu.fine_x() == 5);
}

TEST_CASE(test_ppu_oam_data_increments_on_write_only) {
    Ppu ppu;
    ppu.cpu_write(kOamAddr, 0xFF);
    ppu.cpu_write(kOamData, 0x11);  // wraps to $00
    ppu.cpu_write(kOamData, 0x22);
    ppu.cpu_write(kOamAddr, 0xFF);
    REQUIRE(ppu.cpu_read(kOamData) == 0x11);
    REQUIRE(ppu.cpu_read(kOamData) == 0x11);
    ppu.cpu_write(kOamAddr, 0x00);
    REQUIRE(ppu.cpu_read(kOamData) == 0x22);
}

TEST_CASE(test_ppu_oam_attribute_bytes_drop_unimplemented_bits) {
    Ppu ppu;
    ppu.cpu_write(kOamAddr, 0x06);
    ppu.cpu_write(kOamData, 0xFF);
    ppu.cpu_write(kOamAddr, 0x06);
    REQUIRE(ppu.cpu_read(kOamData) == 0xE3);
}

TEST_CASE(test_ppu_peek_has_no_side_effects) {
    Ppu ppu;
    poke(ppu, 0x2000, 0x11);
    set_address(ppu, 0x2000);
    run_to(ppu, 241, 1);
    ppu.cpu_write(kAddr, 0x21);  // leaves the toggle set
    REQUIRE(ppu.cpu_peek(kStatus) == 0x81);
    REQUIRE(ppu.cpu_peek(kStatus) == 0x81);
    REQUIRE(ppu.cpu_peek(kData) == 0);
    REQUIRE(ppu.vram_address() == 0x2000);
    ppu.cpu_write(kAddr, 0x08);  // still the second write
    REQUIRE(ppu.vram_address() == 0x2108);
}

TEST_CASE(test_ppu_vblank_sets_at_241_1_and_clears_at_261_1) {
    Ppu ppu;
    run_to(ppu, 241, 0);
    REQUIRE((ppu.cpu_peek(kStatus) & 0x80) == 0);
    ppu.tick();
    REQUIRE((ppu.cpu_peek(kStatus) & 0x80) != 0);
    run_to(ppu, 261, 0);
    REQUIRE((ppu.cpu_peek(kStatus) & 0x80) != 0);
    ppu.tick();
    REQUIRE((ppu.cpu_peek(kStatus) & 0x80) == 0);
}

TEST_CASE(test_ppu_raises_one_nmi_per_vblank_when_enabled) {
    Ppu ppu;
    ppu.cpu_write(kCtrl, 0x80);
    run_to(ppu, 241, 0);
    REQUIRE(!ppu.take_nmi());
    ppu.tick();
    REQUIRE(ppu.take_nmi());
    REQUIRE(!ppu.take_nmi());
    ppu.cpu_write(kCtrl, 0x80);  // no new edge
    REQUIRE(!ppu.take_nmi());
    run_to(ppu, 0, 0);
    REQUIRE(!ppu.take_nmi());
    run_to(ppu, 241, 1);
    REQUIRE(ppu.take_nmi());
}

TEST_CASE(test_ppu_no_nmi_when_disabled) {
    Ppu ppu;
    run_to(ppu, 250, 0);
    REQUIRE(!ppu.take_nmi());
}

TEST_CASE(test_ppu_enabling_nmi_during_vblank_raises_it_at_once) {
    Ppu ppu;
    run_to(ppu, 245, 0);
    ppu.cpu_write(kCtrl, 0x80);
    REQUIRE(ppu.take_nmi());
    ppu.cpu_write(kCtrl, 0x00);
    ppu.cpu_write(kCtrl, 0x80);
    REQUIRE(ppu.take_nmi());
    ppu.cpu_read(kStatus);  // vblank gone, so no further edge
    ppu.cpu_write(kCtrl, 0x00);
    ppu.cpu_write(kCtrl, 0x80);
    REQUIRE(!ppu.take_nmi());
}

TEST_CASE(test_ppu_frames_are_full_length_with_rendering_off) {
    Ppu ppu;
    REQUIRE(dots_in_frame(ppu) == kFrameDots);
    REQUIRE(dots_in_frame(ppu) == kFrameDots);
}

TEST_CASE(test_ppu_odd_frames_skip_a_dot_when_rendering) {
    for (u8 mask : {0x08, 0x10}) {  // background, sprites
        Ppu ppu;
        ppu.cpu_write(kMask, mask);
        REQUIRE(dots_in_frame(ppu) == kFrameDots);      // frame 0
        REQUIRE(dots_in_frame(ppu) == kFrameDots - 1);  // frame 1
        REQUIRE(dots_in_frame(ppu) == kFrameDots);
    }
}

TEST_CASE(test_ppu_reset_restores_power_on_state) {
    Ppu ppu;
    ppu.cpu_write(kCtrl, 0x84);
    ppu.cpu_write(kOamAddr, 0x10);
    ppu.cpu_write(kOamData, 0x55);
    poke(ppu, 0x2000, 0x11);
    poke(ppu, 0x3F00, 0x11);
    ppu.cpu_write(kScroll, 0x7D);
    run_to(ppu, 245, 7);
    ppu.reset();
    REQUIRE(ppu.scanline() == 0);
    REQUIRE(ppu.dot() == 0);
    REQUIRE(ppu.frame() == 0);
    REQUIRE(!ppu.take_nmi());
    REQUIRE(ppu.vram_address() == 0);
    REQUIRE(ppu.temp_address() == 0);
    REQUIRE(ppu.fine_x() == 0);
    REQUIRE(ppu.cpu_peek(kStatus) == 0);
    ppu.cpu_write(kOamAddr, 0x10);
    REQUIRE(ppu.cpu_read(kOamData) == 0);
    REQUIRE(fetch(ppu, 0x2000) == 0);
    REQUIRE((fetch(ppu, 0x3F00) & 0x3F) == 0);
    set_address(ppu, 0x2000);
    ppu.cpu_write(kData, 1);
    REQUIRE(ppu.vram_address() == 0x2001);  // increment is back to 1
}
