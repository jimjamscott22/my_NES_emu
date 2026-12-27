# Step 5: Bus and Interrupt Preparation for the PPU — Design Spec

**Date:** 2026-12-27
**Status:** Proposed

## Intent

Step 6 adds the PPU registers at `$2000`–`$2007`. Some of them change state when
read, and the PPU interrupts the CPU at each vblank. This step makes the bus and
CPU ready for that, without adding any PPU behaviour.

## Project review

Reviewed at `1df204a`. 79 tests pass, and the 8,991-record nestest trace matches
with `$02 = $00` and `$03 = $00`.

| Gap | Today |
|-----|-------|
| Side effects | `Bus::read` is `const`. The validator reads the next opcode through it. |
| Stores | 11 of the 17 store opcodes read their target before writing it. |
| Interrupts | `BRK` and `RTI` work. There is no reset vector, NMI or IRQ. |
| Unimplemented opcodes | `step()` runs them as a 2-cycle NOP and says nothing. |

The stores that read their target are `STA` `$95 $9D $99 $81 $91`, `STX` `$96`,
`STY` `$94` and `SAX` `$83 $87 $8F $97`.

This corrects one detail in the Step 4 spec: `STA $2007` in absolute mode (`$8D`)
does **not** read today. Indexed and indirect `STA`, and `SAX $2007`, do.

## Goals

- A bus read can have side effects, and there is a separate read that cannot.
- No store instruction reads its target.
- The CPU can start from the reset vector and take NMI and IRQ.
- An unimplemented opcode is reported instead of executed.
- The full nestest trace keeps passing.

## Non-goals

- PPU registers, VRAM, timing or `$4014` OAM DMA (Step 6).
- Cycle-by-cycle emulation, including dummy reads and writes.
- The 29 unofficial opcodes nestest does not use.
- APU, controllers, more mappers, CI.

## Design

### 1. Reads with and without side effects

```cpp
u8 read(u16 addr);        // what the CPU does; may change device state
u8 peek(u16 addr) const;  // same value, changes nothing
```

`validate_trace` keeps taking `const Bus&` and uses `peek`. So does the CLI when
it prints the result bytes. The `const` then lets the compiler stop inspection
code from triggering side effects.

### 2. A port for the PPU

Nothing on the bus has a read side effect yet, so "stores do not read" cannot be
tested. This step adds the interface Step 6 will implement:

```cpp
class IoDevice {
public:
    virtual ~IoDevice() = default;
    virtual u8 cpu_read(u16 reg) = 0;
    virtual u8 cpu_peek(u16 reg) const = 0;
    virtual void cpu_write(u16 reg, u8 data) = 0;
};

void Bus::attach_ppu(IoDevice& ppu);  // not owned; must outlive the bus
```

With a device attached, `$2000`–`$3FFF` go to it as register `addr & 7`, with or
without a cartridge. With none attached, the bus behaves as it does today.
`Bus::reset()` clears RAM and leaves the device attached and untouched.

### 3. Stores do not read

Addressing modes split in two: one function computes the effective address
(`EffectiveAddress { addr, page_crossed }`), and the existing value-returning
modes read on top of it. Stores, including `SAX`, use the address-only form.
Loads, ALU and read-modify-write instructions are unchanged. Reading the pointer
for `(zp,X)` and `(zp),Y` stays, since that is a read of zero page, not of the
target. Cycle counts do not change.

Zero-page stores cannot reach a device, so their change is not observable in a
test. It is made for consistency and covered by the existing behaviour tests.

### 4. Reset vector

- `reset()` reads the start address from `$FFFC/$FFFD`.
- `reset(u16 start_address)` stays for tests and nestest, but loses its `0xC000`
  default. Every current caller already passes an address.

Both set A, X and Y to 0, SP to `$FD`, P to `$24`, the cycle counter to 0, and
drop a pending NMI. This models power-on. A reset-button reset, which keeps A, X
and Y and lowers SP by 3, has no caller yet and is left out.

The counter stays at 0, although hardware spends 7 cycles on reset. The validator
already adds that offset. Step 6 must account for it when it aligns PPU timing.

### 5. NMI and IRQ

```cpp
void trigger_nmi();                // edge: serviced once
void set_irq_line(bool asserted);  // level: serviced while asserted and I is clear
```

At the start of `step()`, a pending NMI is serviced first, then an asserted IRQ if
I is clear. Servicing is a whole step of its own: push PC high, PC low and P (bit 4
clear, bit 5 set), set I, load the vector (`$FFFA` for NMI, `$FFFE` for IRQ) and
add 7 cycles. No instruction runs in that step. `BRK` shares the code and still
pushes bit 4 set.

`reset` does not change the IRQ line, which belongs to the device driving it.

### 6. Unimplemented opcodes

`step()` throws `std::runtime_error` naming the opcode and address. PC, cycles and
registers are left as they were. Pending interrupts are serviced before the opcode
is looked at.

`supports_opcode` keeps its meaning. The table marks an unimplemented entry with a
null handler, so official `NOP` no longer needs a special case.

## Approaches

**Side-effect reads**

| Approach | Trade-off |
|----------|-----------|
| **`read` non-const, plus `peek` const** (chosen) | The compiler separates the two. One new function to keep in step with `read`. |
| Keep `read` const, make device state `mutable` | No signature change, but `const` stops meaning anything for inspection code. |

**Making reads observable**

| Approach | Trade-off |
|----------|-----------|
| **`IoDevice` port now** (chosen) | Small production seam that Step 6 uses directly. Designs part of the PPU boundary early. |
| Virtual `Bus::read`/`write`, subclassed in tests | Less code, but a seam only tests want, and a virtual call on every access. |
| Leave it to Step 6 | Smallest step, but the store fix ships untested. |

**Reporting unimplemented opcodes**

| Approach | Trade-off |
|----------|-----------|
| **Throw** (chosen) | Cannot be ignored, matches the cartridge loader and validator. A future main loop must catch it. |
| `step()` returns a status | No exceptions, but callers can ignore it and spin on the same address. |
| Halted flag | Close to how JAM opcodes behave, but easy to miss and needs a way out. |

## Known limitations

Each follows from instruction-level emulation and can be revisited when a ROM
needs it.

- Real indexed stores do a dummy read before writing, and read-modify-write does a
  dummy write. Neither is emulated, so "stores do not read" is a simplification:
  on hardware `STA $2000,X` does touch the register first.
- On hardware, `CLI`, `SEI` and `PLP` change IRQ recognition one instruction late.
  Here it is immediate.
- NMI taking over a `BRK` or IRQ sequence, and the branch polling delay, are not
  emulated.
