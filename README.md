# 4-Channel DMA Controller (Verilog) with C Driver and Testbenches

![tests](https://github.com/gkarthik04/dma-controller/actions/workflows/tests.yml/badge.svg)

A DMA controller that copies 32-bit words inside a 256-word memory. Four channels share one memory
port through a round-robin arbiter and are programmed over an APB register interface.
Verified in simulation with Python (cocotb) tests, and with a C driver run against the RTL in
Verilator and checked against a C++ reference model.

## Block overview

    CPU side (APB) -> channel registers -> round-robin arbiter -> transfer engine -> RAM
                                |
                                +-> interrupt

## Register map (byte addresses)
Channel `n` starts at `n * 0x20`.

| Offset | Name   | Bits                                                     |
|--------|--------|----------------------------------------------------------|
| 0x00   | SRC    | [7:0] source word address                                |
| 0x04   | DST    | [7:0] destination word address                           |
| 0x08   | LEN    | [8:0] number of words (0 to 256)                         |
| 0x0C   | CTRL   | bit0 start (write 1), bit1 interrupt enable              |
| 0x10   | STATUS | bit0 busy, bit1 done, bit2 error (write 1 to clear 1, 2) |

`0x80` IRQ_STATUS (read only): bit `n` is set while channel `n` has a pending interrupt.

Accesses to unmapped or unaligned addresses, and writes to IRQ_STATUS, return `PSLVERR`.

## Behaviour
- The engine moves one word per turn (READ then WRITE, 2 clock cycles), then the arbiter picks
  the next busy channel after the one just served.
- A transfer that would run past the end of memory sets `error` and writes nothing.
- LEN = 0 sets `done` immediately.
- A channel's configuration registers are locked while it is busy; other channels stay writable.
- `irq` is the OR of all channels with `done` set and interrupts enabled.

## Limitations
- Single memory port, no bursts, no descriptor chaining, fixed at 4 channels.
- APB is used without wait states.
- Overlapping regions are copied lowest address first (not `memmove` behaviour). If concurrent
  channels write regions that others read, the result depends on arbitration timing.
- Upper bits of register writes are ignored.
- Simulation only; not synthesized or run on an FPGA.

## C driver and C++ tests
`sw/dma_driver.c` is a register-level driver with no OS or library calls; register access is passed
in as function pointers. `sw/test_main.cpp` connects it to the Verilated RTL over APB and runs 7
tests, including 1000 random single-channel transfers and 200 rounds with all channels running.
The driver runs on the host PC against the simulated hardware, not on an embedded CPU.

Needs Verilator and gcc/g++ (Linux, macOS or WSL):

    ./run_c_tests.sh

## Python tests
Needs Python 3, Icarus Verilog and `pip install cocotb`.

    python run_tests.py

12 tests, covering boundaries, range errors, overlap, APB errors, interrupts, register locking,
round-robin order, reset during transfers, 300 random single-channel transfers and 100 random
rounds with all four channels.

## Layout
    rtl/   dma.v, rr_arbiter.v, ram.v, top.v
    tb/    model.py (reference model), test_dma.py (tests)
    sw/    dma_driver.c/.h, dma_model.hpp, test_main.cpp
