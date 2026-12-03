"""cocotb tests: drive the RTL and compare it with the Python reference model."""
import random

import cocotb
from cocotb.clock import Clock
from cocotb.triggers import FallingEdge

from model import MEM_WORDS, dma_model

SRC, DST, LEN, CTRL, STATUS = range(5)
BUSY, DONE, ERROR = 1, 2, 4
START, IRQ_EN = 1, 2


async def reset(dut):
    dut.reg_we.value = 0
    dut.reg_addr.value = 0
    dut.reg_wdata.value = 0
    dut.rst_n.value = 0
    for _ in range(3):
        await FallingEdge(dut.clk)
    dut.rst_n.value = 1
    await FallingEdge(dut.clk)


async def setup(dut):
    cocotb.start_soon(Clock(dut.clk, 10, unit="ns").start())
    await reset(dut)


async def write(dut, addr, data):
    dut.reg_addr.value = addr
    dut.reg_wdata.value = data
    dut.reg_we.value = 1
    await FallingEdge(dut.clk)
    dut.reg_we.value = 0


async def read(dut, addr):
    dut.reg_addr.value = addr
    await FallingEdge(dut.clk)
    return int(dut.reg_rdata.value)


def fill_memory(dut):
    data = [random.getrandbits(32) for _ in range(MEM_WORDS)]
    for i, word in enumerate(data):
        dut.u_ram.mem[i].value = word
    return data


def dump_memory(dut):
    return [int(dut.u_ram.mem[i].value) for i in range(MEM_WORDS)]


async def wait_finished(dut, limit=600):
    for _ in range(limit):
        status = await read(dut, STATUS)
        if status & (DONE | ERROR) and not status & BUSY:
            return status
    raise AssertionError("DMA did not finish (timeout)")


async def run_and_check(dut, src, dst, length, ctrl=START):
    before = fill_memory(dut)
    await FallingEdge(dut.clk)
    await write(dut, SRC, src)
    await write(dut, DST, dst)
    await write(dut, LEN, length)
    await write(dut, CTRL, ctrl)
    status = await wait_finished(dut)
    expected, done, error = dma_model(before, src, dst, length)
    case = f"src={src} dst={dst} len={length}"
    assert bool(status & DONE) == done, f"done mismatch: {case}"
    assert bool(status & ERROR) == error, f"error mismatch: {case}"
    assert dump_memory(dut) == expected, f"memory mismatch: {case}"


@cocotb.test()
async def reset_values(dut):
    await setup(dut)
    for addr in (SRC, DST, LEN, CTRL, STATUS):
        assert await read(dut, addr) == 0
    assert int(dut.irq.value) == 0


@cocotb.test()
async def basic_copy(dut):
    await setup(dut)
    await run_and_check(dut, 0, 128, 16)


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
async def interrupt_and_clear(dut):
    await setup(dut)
    await run_and_check(dut, 0, 64, 8, ctrl=START)
    assert int(dut.irq.value) == 0, "irq raised while disabled"
    await run_and_check(dut, 0, 64, 8, ctrl=START | IRQ_EN)
    assert int(dut.irq.value) == 1, "irq missing after done"
    await write(dut, STATUS, DONE)
    assert int(dut.irq.value) == 0, "irq not cleared"
    assert await read(dut, STATUS) == 0


@cocotb.test()
async def registers_locked_while_busy(dut):
    await setup(dut)
    before = fill_memory(dut)
    await FallingEdge(dut.clk)
    await write(dut, SRC, 0)
    await write(dut, DST, 100)
    await write(dut, LEN, 32)
    await write(dut, CTRL, START)
    assert await read(dut, STATUS) & BUSY
    await write(dut, DST, 200)
    await write(dut, LEN, 1)
    await write(dut, CTRL, START)
    await wait_finished(dut)
    assert await read(dut, DST) == 100
    assert await read(dut, LEN) == 32
    assert dump_memory(dut) == dma_model(before, 0, 100, 32)[0]


@cocotb.test()
async def reset_during_transfer(dut):
    await setup(dut)
    fill_memory(dut)
    await FallingEdge(dut.clk)
    await write(dut, DST, 128)
    await write(dut, LEN, 64)
    await write(dut, CTRL, START)
    for _ in range(20):
        await FallingEdge(dut.clk)
    await reset(dut)
    assert await read(dut, STATUS) == 0
    frozen = dump_memory(dut)
    for _ in range(50):
        await FallingEdge(dut.clk)
    assert dump_memory(dut) == frozen, "memory changed after reset"
    await run_and_check(dut, 3, 90, 12)


@cocotb.test()
async def random_transfers(dut):
    await setup(dut)
    for _ in range(300):
        length = random.choice([0, 1, random.randint(2, 32), random.randint(33, 256)])
        await run_and_check(dut, random.randrange(256), random.randrange(256), length,
                            ctrl=random.choice([START, START | IRQ_EN]))
        await write(dut, STATUS, DONE | ERROR)
