#pragma once

#include "types.h"

// A memory-mapped device on the CPU bus, such as the PPU. `reg` is the register
// index within the device's mirrored range.
class IoDevice {
public:
    virtual ~IoDevice() = default;

    // A CPU read, which may change device state.
    virtual u8 cpu_read(u16 reg) = 0;
    // The value cpu_read would return, without changing anything.
    virtual u8 cpu_peek(u16 reg) const = 0;
    virtual void cpu_write(u16 reg, u8 data) = 0;
};
