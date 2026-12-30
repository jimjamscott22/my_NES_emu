#include "console.h"
#include "test_framework.h"

#include <vector>

namespace {
constexpr u32 kFrameCpuCycles = 341 * 262 / 3;

u32 ppu_position(const Ppu& ppu) {
    return ppu.scanline() * 341u + ppu.dot();
}

// Copies `program` to $0200 and starts there.
void start(Console& console, const std::vector<u8>& program) {
    console.bus().load(program, 0x0200);
    console.reset(0x0200);
}

u64 step_cycles(Console& console) {
    const u64 before = console.cpu().cycles();
    console.step();
    return console.cpu().cycles() - before;
}
}

TEST_CASE(test_console_reset_runs_the_ppu_through_the_reset_cycles) {
    Console console;
    console.reset(0x0200);
    REQUIRE(console.cpu().cycles() == 0);
    REQUIRE(console.ppu().scanline() == 0);
    REQUIRE(console.ppu().dot() == 21);  // as in nestest.log at CYC:7
}

TEST_CASE(test_console_clocks_three_dots_per_cpu_cycle) {
    Console console;
    start(console, {0xA9, 0x00, 0x4C, 0x02, 0x02});  // LDA #0; JMP self
    console.step();
    REQUIRE(ppu_position(console.ppu()) == 21 + 6);
    console.step();
    REQUIRE(ppu_position(console.ppu()) == 21 + 15);
}

TEST_CASE(test_console_reset_uses_the_reset_vector_and_cartridge_chr) {
    std::vector<u8> rom(16 + 0x4000 + 0x2000, 0);
    rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1A;
    rom[4] = 1; rom[5] = 1;
    // LDA #0; STA $2006; STA $2006; LDA $2007; LDA $2007
    const std::vector<u8> program{0xA9, 0x00, 0x8D, 0x06, 0x20, 0x8D, 0x06, 0x20,
                                  0xAD, 0x07, 0x20, 0xAD, 0x07, 0x20};
    for (size_t i = 0; i < program.size(); ++i) {
        rom[16 + i] = program[i];
    }
    rom[16 + 0x3FFD] = 0xC0;
    rom[16 + 0x4000] = 0x5C;
    Console console;
    console.insert_cartridge(Cartridge::from_ines(rom));
    console.reset();
    REQUIRE(console.cpu().pc() == 0xC000);
    REQUIRE(console.ppu().dot() == 21);
    for (int i = 0; i < 5; ++i) {
        console.step();
    }
    REQUIRE(console.cpu().a() == 0x5C);
}

TEST_CASE(test_console_program_can_poll_for_vblank) {
    Console console;
    start(console, {0x2C, 0x02, 0x20,    // BIT $2002
                    0x10, 0xFB,          // BPL back
                    0xA9, 0x01});        // LDA #1
    u32 steps = 0;
    while (console.cpu().a() != 1 && steps < 20000) {
        console.step();
        ++steps;
    }
    REQUIRE(console.cpu().a() == 1);
    REQUIRE(console.ppu().scanline() == 241);
}

TEST_CASE(test_console_register_access_sees_the_ppu_at_the_last_cycle) {
    Console console;
    start(console, {0xAD, 0x02, 0x20});  // LDA $2002: 4 cycles, reads on the last
    while (ppu_position(console.ppu()) < 241 * 341 + 1 - 9) {
        console.ppu().tick();
    }
    const u32 before = ppu_position(console.ppu());
    console.step();  // vblank starts 9 dots in: the read on cycle 4 sees it
    REQUIRE((console.cpu().a() & 0x80) != 0);
    REQUIRE(ppu_position(console.ppu()) == before + 12);
}

TEST_CASE(test_console_vblank_nmi_fires_once_per_frame) {
    Console console;
    console.bus().load({0xE6, 0x10, 0x40}, 0x0300);  // INC $10; RTI
    console.bus().write(0xFFFA, 0x00);
    console.bus().write(0xFFFB, 0x03);
    start(console, {0xA9, 0x80, 0x8D, 0x00, 0x20,    // LDA #$80; STA $2000
                    0x4C, 0x05, 0x02});              // JMP self
    while (console.cpu().cycles() < kFrameCpuCycles * 3) {
        console.step();
    }
    REQUIRE(console.bus().peek(0x0010) == 3);
}

TEST_CASE(test_console_enabling_nmi_during_vblank_interrupts_after_the_store) {
    Console console;
    console.bus().write(0xFFFB, 0x03);
    start(console, {0xA9, 0x80, 0x8D, 0x00, 0x20, 0xEA});
    while (console.ppu().scanline() != 245) {
        console.ppu().tick();
    }
    console.step();
    console.step();
    REQUIRE(console.cpu().pc() == 0x0205);
    REQUIRE(step_cycles(console) == 7);
    REQUIRE(console.cpu().pc() == 0x0300);
}

TEST_CASE(test_console_oam_dma_copies_a_page_from_the_oam_address) {
    Console console;
    for (u16 i = 0; i < 256; ++i) {
        console.bus().write(static_cast<u16>(0x0300 + i), static_cast<u8>(i ^ 0x5A));
    }
    // LDA #$04; STA $2003; LDA #$03; STA $4014
    start(console, {0xA9, 0x04, 0x8D, 0x03, 0x20, 0xA9, 0x03, 0x8D, 0x14, 0x40});
    for (int i = 0; i < 4; ++i) {
        console.step();
    }
    for (u16 i = 0; i < 256; i += 4) {  // skip the masked attribute bytes
        console.bus().write(0x2003, static_cast<u8>(4 + i));
        REQUIRE(console.bus().read(0x2004) == static_cast<u8>(i ^ 0x5A));
    }
    console.bus().write(0x2003, 0x03);
    REQUIRE(console.bus().read(0x2004) == static_cast<u8>(255 ^ 0x5A));  // wrapped
}

TEST_CASE(test_console_oam_dma_stalls_513_cycles_from_an_even_cycle) {
    Console console;
    // LDA $00 (3); STA $4014 (4) ends on cycle 7 + 7 = 14
    start(console, {0xA5, 0x00, 0x8D, 0x14, 0x40, 0xEA});
    console.step();
    const u32 before = ppu_position(console.ppu());
    REQUIRE(step_cycles(console) == 4 + 513);
    REQUIRE(ppu_position(console.ppu()) - before == (4 + 513) * 3);
    REQUIRE(step_cycles(console) == 2);  // only once
}

TEST_CASE(test_console_oam_dma_stalls_514_cycles_from_an_odd_cycle) {
    Console console;
    // LDA #0 (2); STA $4014 (4) ends on cycle 6 + 7 = 13
    start(console, {0xA9, 0x00, 0x8D, 0x14, 0x40});
    console.step();
    REQUIRE(step_cycles(console) == 4 + 514);
}

TEST_CASE(test_console_reset_drops_a_pending_oam_dma) {
    Console console;
    console.bus().write(0x4014, 0x02);
    start(console, {0xEA});
    REQUIRE(step_cycles(console) == 2);
}

TEST_CASE(test_bus_without_ppu_keeps_4014_as_memory) {
    Bus bus; Cpu6502 cpu(bus);
    bus.load({0xA9, 0x02, 0x8D, 0x14, 0x40}, 0x0200);
    cpu.reset(0x0200);
    cpu.step();
    cpu.step();
    REQUIRE(bus.read(0x4014) == 0x02);
    REQUIRE(cpu.cycles() == 6);
}
