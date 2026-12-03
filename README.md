# DMA Controller (Verilog) with C Driver and Testbenches

A small single-channel DMA controller that copies 32-bit words inside a 256-word memory,
verified in simulation two ways: Python (cocotb) tests, and a C driver run against the RTL with
Verilator and checked against a C++ reference model.

## Register map

| Addr | Name   | Bits                                                   |
|------|--------|--------------------------------------------------------|
| 0    | SRC    | [7:0] source word address                              |
| 1    | DST    | [7:0] destination word address                         |
| 2    | LEN    | [8:0] number of words (0 to 256)                       |
| 3    | CTRL   | bit0 start (write 1), bit1 interrupt enable            |
| 4    | STATUS | bit0 busy, bit1 done, bit2 error (write 1 to clear 1, 2) |

## Behaviour
- FSM: IDLE -> READ -> WRITE, repeating READ/WRITE once per word (2 clock cycles per word).
- A transfer that would run past the end of memory sets `error` and writes nothing.
- LEN = 0 sets `done` immediately.
- Configuration registers are locked while busy.
- `irq` is high while `done` is set and interrupts are enabled.

## Limitations
- Single channel, single-port memory, no bus protocol (such as AXI) and no bursts.
- Overlapping regions are copied lowest address first (not `memmove` behaviour).
- Upper bits of register writes are ignored.
- Simulation only; not synthesized or run on an FPGA.

## C driver and C++ tests
`sw/dma_driver.c` is a register-level driver with no OS or library calls; register access is passed
in as function pointers. `sw/test_main.cpp` connects it to the Verilated RTL and runs 6 tests,
including polled and interrupt-driven copies and 1000 random transfers. The driver runs on the host
PC against the simulated hardware, not on an embedded CPU.

Needs Verilator and gcc/g++ (Linux, macOS or WSL):

    ./run_c_tests.sh

## Run the Python tests
Needs Python 3, Icarus Verilog and `pip install cocotb`.

    python run_tests.py

9 tests: reset values, basic copy, boundary lengths, out-of-range requests, overlapping
regions, interrupt set/clear, register locking, reset during a transfer, and 300 random transfers.

## Layout
    rtl/   dma.v, ram.v, top.v
    tb/    model.py (reference model), test_dma.py (tests)
    sw/    dma_driver.c/.h, dma_model.hpp, test_main.cpp
