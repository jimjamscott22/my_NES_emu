#include "bus.h"
#include "cpu.h"
#include "io_device.h"
#include "test_framework.h"
#include "validation.h"

#include <sstream>
#include <utility>
#include <vector>

namespace {
// Stands in for the PPU: counts reads so side effects are observable.
class RecordingDevice : public IoDevice {
public:
    u8 value{0};
    int reads{0};
    std::vector<std::pair<u16, u8>> writes;

    u8 cpu_read(u16) override { ++reads; return value; }
    u8 cpu_peek(u16) const override { return value; }
    void cpu_write(u16 reg, u8 data) override { writes.push_back({reg, data}); }
};
}

TEST_CASE(test_bus_routes_ppu_range_to_device_mirrored_every_8_bytes) {
    Bus bus; RecordingDevice ppu; ppu.value = 0x5A;
    bus.attach_ppu(ppu);
    bus.write(0x3FFF, 0x11);
    REQUIRE(bus.read(0x2002) == 0x5A);
    REQUIRE(bus.read(0x200A) == 0x5A);
    REQUIRE(ppu.reads == 2);
    REQUIRE((ppu.writes == std::vector<std::pair<u16, u8>>{{7, 0x11}}));
    bus.write(0x4000, 0x22);
    REQUIRE(ppu.writes.size() == 1);
}

TEST_CASE(test_bus_peek_has_no_side_effects) {
    Bus bus; RecordingDevice ppu; ppu.value = 0x80;
    bus.attach_ppu(ppu);
    bus.write(0x0010, 0x42);
    REQUIRE(bus.peek(0x2002) == 0x80);
    REQUIRE(bus.peek(0x0010) == 0x42);
    REQUIRE(ppu.reads == 0);
    bus.reset();
    REQUIRE(bus.peek(0x2002) == 0x80);  // reset keeps the device
}

TEST_CASE(test_validation_peeks_the_opcode) {
    Bus bus; Cpu6502 cpu(bus); RecordingDevice ppu; ppu.value = 0xEA;
    bus.attach_ppu(ppu);
    cpu.reset(0x2000);
    std::istringstream log("2000 A:00 X:00 Y:00 P:24 SP:FD CYC:7");
    REQUIRE(validate_trace(cpu, bus, log) == 1);
    REQUIRE(ppu.reads == 1);  // the CPU's own fetch only
}
