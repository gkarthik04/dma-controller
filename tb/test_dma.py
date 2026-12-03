"""cocotb tests: drive the RTL and compare it with the Python reference model."""
import random

import cocotb
from cocotb.clock import Clock
from cocotb.triggers import FallingEdge, ReadOnly, RisingEdge

from model import MEM_WORDS, dma_model

SRC, DST, LEN, CTRL, STATUS = 0x00, 0x04, 0x08, 0x0C, 0x10
IRQ_STATUS = 0x80
CHANNELS = 4
BUSY, DONE, ERROR = 1, 2, 4
START, IRQ_EN = 1, 2


def reg(ch, offset):
    return ch * 0x20 + offset


async def reset(dut):
    for sig in (dut.psel, dut.penable, dut.pwrite, dut.paddr, dut.pwdata):
        sig.value = 0
    dut.rst_n.value = 0
    for _ in range(3):
        await FallingEdge(dut.clk)
    dut.rst_n.value = 1
    await FallingEdge(dut.clk)


async def setup(dut):
    cocotb.start_soon(Clock(dut.clk, 10, unit="ns").start())
    await reset(dut)


async def apb(dut, addr, write_data=None):
    """One APB transfer (setup then access). Returns (read_data, slave_error)."""
    dut.psel.value = 1
    dut.penable.value = 0
    dut.pwrite.value = int(write_data is not None)
    dut.paddr.value = addr
    dut.pwdata.value = write_data or 0
    await FallingEdge(dut.clk)
    dut.penable.value = 1
    await ReadOnly()
    result = int(dut.prdata.value), int(dut.pslverr.value)
    await FallingEdge(dut.clk)
    dut.psel.value = 0
    dut.penable.value = 0
    return result


async def write(dut, addr, data):
    await apb(dut, addr, data)


async def read(dut, addr):
    return (await apb(dut, addr))[0]


def fill_memory(dut):
    data = [random.getrandbits(32) for _ in range(MEM_WORDS)]
    for i, word in enumerate(data):
        dut.u_ram.mem[i].value = word
    return data


def dump_memory(dut):
    return [int(dut.u_ram.mem[i].value) for i in range(MEM_WORDS)]


async def wait_finished(dut, ch, limit=600):
    for _ in range(limit):
        status = await read(dut, reg(ch, STATUS))
        if status & (DONE | ERROR) and not status & BUSY:
            return status
    raise AssertionError(f"channel {ch} did not finish (timeout)")


async def program(dut, ch, src, dst, length, ctrl=START):
    await write(dut, reg(ch, SRC), src)
    await write(dut, reg(ch, DST), dst)
    await write(dut, reg(ch, LEN), length)
    await write(dut, reg(ch, CTRL), ctrl)


async def run_and_check(dut, src, dst, length, ctrl=START, ch=0):
    before = fill_memory(dut)
    await FallingEdge(dut.clk)
    await program(dut, ch, src, dst, length, ctrl)
    status = await wait_finished(dut, ch)
    expected, done, error = dma_model(before, src, dst, length)
    case = f"ch={ch} src={src} dst={dst} len={length}"
    assert bool(status & DONE) == done, f"done mismatch: {case}"
    assert bool(status & ERROR) == error, f"error mismatch: {case}"
    assert dump_memory(dut) == expected, f"memory mismatch: {case}"


@cocotb.test()
async def reset_values(dut):
    await setup(dut)
    for ch in range(CHANNELS):
        for offset in (SRC, DST, LEN, CTRL, STATUS):
            assert await read(dut, reg(ch, offset)) == 0
    assert await read(dut, IRQ_STATUS) == 0
    assert int(dut.irq.value) == 0


@cocotb.test()
async def basic_copy_on_each_channel(dut):
    await setup(dut)
    for ch in range(CHANNELS):
        await run_and_check(dut, 0, 128, 16, ch=ch)


@cocotb.test()
async def boundary_lengths(dut):
    await setup(dut)
    for src, dst, length in [(0, 0, 0), (5, 200, 1), (0, 0, 256), (255, 0, 1), (0, 255, 1)]:
        await run_and_check(dut, src, dst, length)


@cocotb.test()
async def out_of_range_is_rejected(dut):
    await setup(dut)
    for src, dst, length in [(250, 0, 10), (0, 250, 10), (1, 0, 256), (0, 0, 257)]:
        await run_and_check(dut, src, dst, length)


@cocotb.test()
async def overlapping_regions(dut):
    await setup(dut)
    await run_and_check(dut, 10, 12, 20)
    await run_and_check(dut, 12, 10, 20)


@cocotb.test()
async def apb_slave_errors(dut):
    await setup(dut)
    for addr in (0x14, 0x1C, 0x01, 0x84, 0xFC):
        assert (await apb(dut, addr))[1] == 1, f"no error for address {addr:#x}"
    assert (await apb(dut, IRQ_STATUS, 0xF))[1] == 1, "write to read-only register"
    assert (await apb(dut, reg(3, STATUS)))[1] == 0


@cocotb.test()
async def interrupts_per_channel(dut):
    await setup(dut)
    await run_and_check(dut, 0, 64, 8, ctrl=START, ch=1)
    assert int(dut.irq.value) == 0, "irq raised while disabled"
    await run_and_check(dut, 0, 64, 8, ctrl=START | IRQ_EN, ch=2)
    assert int(dut.irq.value) == 1, "irq missing after done"
    assert await read(dut, IRQ_STATUS) == 0b0100
    await write(dut, reg(2, STATUS), DONE)
    assert int(dut.irq.value) == 0, "irq not cleared"
    assert await read(dut, reg(2, STATUS)) == 0


@cocotb.test()
async def registers_locked_while_busy(dut):
    await setup(dut)
    before = fill_memory(dut)
    await FallingEdge(dut.clk)
    await program(dut, 0, 0, 100, 32)
    assert await read(dut, reg(0, STATUS)) & BUSY
    await write(dut, reg(0, DST), 200)
    await write(dut, reg(0, LEN), 1)
    await write(dut, reg(0, CTRL), START)
    await wait_finished(dut, 0)
    assert await read(dut, reg(0, DST)) == 100
    assert await read(dut, reg(0, LEN)) == 32
    assert dump_memory(dut) == dma_model(before, 0, 100, 32)[0]


@cocotb.test()
async def arbiter_is_round_robin(dut):
    await setup(dut)
    served = []

    async def monitor():
        while True:
            await RisingEdge(dut.clk)
            if int(dut.u_dma.mem_we.value):
                served.append((int(dut.u_dma.cur.value), int(dut.u_dma.busy.value)))

    cocotb.start_soon(monitor())
    for ch in range(CHANNELS):
        await program(dut, ch, ch * 64, ch * 64 + 32, 32)
    for ch in range(CHANNELS):
        await wait_finished(dut, ch)
    contended = [c for c, busy in served if busy == 0b1111]
    assert len(contended) > 40, "channels never competed"
    for a, b in zip(contended, contended[1:]):
        assert b == (a + 1) % CHANNELS, f"unfair order: {a} then {b}"


@cocotb.test()
async def reset_during_transfer(dut):
    await setup(dut)
    fill_memory(dut)
    await FallingEdge(dut.clk)
    await program(dut, 0, 0, 128, 64)
    await program(dut, 1, 64, 192, 64)
    for _ in range(20):
        await FallingEdge(dut.clk)
    await reset(dut)
    assert await read(dut, reg(0, STATUS)) == 0
    assert await read(dut, reg(1, STATUS)) == 0
    frozen = dump_memory(dut)
    for _ in range(50):
        await FallingEdge(dut.clk)
    assert dump_memory(dut) == frozen, "memory changed after reset"
    await run_and_check(dut, 3, 90, 12)


@cocotb.test()
async def random_single_channel(dut):
    await setup(dut)
    for _ in range(300):
        ch = random.randrange(CHANNELS)
        length = random.choice([0, 1, random.randint(2, 32), random.randint(33, 256)])
        await run_and_check(dut, random.randrange(256), random.randrange(256), length,
                            ctrl=random.choice([START, START | IRQ_EN]), ch=ch)
        await write(dut, reg(ch, STATUS), DONE | ERROR)


@cocotb.test()
async def random_concurrent_channels(dut):
    await setup(dut)
    for _ in range(100):
        expected = fill_memory(dut)
        await FallingEdge(dut.clk)
        for ch in random.sample(range(CHANNELS), CHANNELS):
            length = random.randint(1, 32)
            src = ch * 64 + random.randint(0, 64 - length)
            dst = ch * 64 + random.randint(0, 64 - length)
            expected = dma_model(expected, src, dst, length)[0]
            await program(dut, ch, src, dst, length)
        for ch in range(CHANNELS):
            assert await wait_finished(dut, ch) & DONE
        assert dump_memory(dut) == expected
