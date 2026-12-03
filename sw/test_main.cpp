// Runs the C driver against the Verilog RTL (compiled by Verilator)
// and checks the results against the C++ reference model.
#include <cstdio>
#include <cstdlib>
#include <random>

#include "Vtop.h"
#include "Vtop___024root.h"
#include "verilated.h"

#include "dma_driver.h"
#include "dma_model.hpp"

static Vtop *top;
static int failures = 0;
static std::mt19937 rng(1234);

#define CHECK(cond, msg) \
    do { if (!(cond)) { std::printf("  FAIL: %s (line %d)\n", msg, __LINE__); failures++; } } while (0)

static void tick() {
    top->clk = 0; top->eval();
    top->clk = 1; top->eval();
}

// APB transfer: one setup cycle, then one access cycle.
static void apb_setup(uint32_t addr, bool write, uint32_t value) {
    top->psel = 1; top->penable = 0;
    top->pwrite = write; top->paddr = addr; top->pwdata = value;
    tick();
    top->penable = 1;
    top->clk = 0; top->eval();
}

static void apb_end() {
    top->clk = 1; top->eval();
    top->psel = 0; top->penable = 0;
}

static uint32_t bus_read(void *, uint32_t addr) {
    apb_setup(addr, false, 0);
    uint32_t value = top->prdata;
    apb_end();
    return value;
}

static void bus_write(void *, uint32_t addr, uint32_t value) {
    apb_setup(addr, true, value);
    apb_end();
}

static const dma_dev_t dev = {bus_read, bus_write, nullptr};

static void reset() {
    top->psel = 0;
    top->penable = 0;
    top->rst_n = 0;
    for (int i = 0; i < 3; i++) tick();
    top->rst_n = 1;
    tick();
}

static Memory fill_memory() {
    Memory m;
    for (size_t i = 0; i < m.size(); i++) {
        m[i] = rng();
        top->rootp->top__DOT__u_ram__DOT__mem[i] = m[i];
    }
    return m;
}

static bool memory_equals(const Memory &m) {
    for (size_t i = 0; i < m.size(); i++)
        if (top->rootp->top__DOT__u_ram__DOT__mem[i] != m[i]) return false;
    return true;
}

static void transfer(uint32_t ch, uint32_t src, uint32_t dst, uint32_t len, bool use_irq) {
    Memory expected = fill_memory();
    bool ok = dma_model(expected, src, dst, len);
    CHECK(dma_start(&dev, ch, src, dst, len, use_irq) == DMA_OK, "start");
    if (use_irq && ok) {
        for (int i = 0; i < 600 && !top->irq; i++) tick();
        CHECK(top->irq, "interrupt not raised");
        CHECK(bus_read(nullptr, DMA_REG_IRQ_STATUS) == (1u << ch), "wrong interrupt source");
    }
    CHECK(dma_wait(&dev, ch, 600) == (ok ? DMA_OK : DMA_ERR_RANGE), "result code");
    CHECK(memory_equals(expected), "memory differs from model");
    dma_clear_status(&dev, ch);
    CHECK(bus_read(nullptr, DMA_CHANNEL_REG(ch, DMA_REG_STATUS)) == 0, "status not cleared");
    CHECK(!top->irq, "interrupt not cleared");
}

// All four channels run together, each inside its own 64-word region.
static void concurrent() {
    Memory expected = fill_memory();
    for (uint32_t ch = 0; ch < DMA_CHANNELS; ch++) {
        uint32_t len = 1 + rng() % 32;
        uint32_t src = ch * 64 + rng() % (64 - len + 1);
        uint32_t dst = ch * 64 + rng() % (64 - len + 1);
        dma_model(expected, src, dst, len);
        CHECK(dma_start(&dev, ch, src, dst, len, 0) == DMA_OK, "start");
    }
    for (uint32_t ch = 0; ch < DMA_CHANNELS; ch++)
        CHECK(dma_wait(&dev, ch, 600) == DMA_OK, "wait");
    CHECK(memory_equals(expected), "memory differs from model");
    for (uint32_t ch = 0; ch < DMA_CHANNELS; ch++) dma_clear_status(&dev, ch);
}

static void run(const char *name, void (*test)()) {
    int before = failures;
    reset();
    test();
    std::printf("%s %s\n", failures == before ? "PASS" : "FAIL", name);
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    top = new Vtop;

    run("polled copy on each channel", [] {
        for (uint32_t ch = 0; ch < DMA_CHANNELS; ch++) transfer(ch, 0, 128, 16, false);
    });
    run("interrupt-driven copy on each channel", [] {
        for (uint32_t ch = 0; ch < DMA_CHANNELS; ch++) transfer(ch, 8, 100, 32, true);
    });
    run("boundaries", [] {
        transfer(0, 0, 0, 0, false); transfer(1, 0, 0, 256, false);
        transfer(2, 255, 0, 1, false); transfer(3, 250, 0, 10, false);
        transfer(0, 0, 250, 10, false);
    });
    run("driver rejects bad arguments", [] {
        CHECK(dma_start(&dev, 4, 0, 0, 1, 0) == DMA_ERR_ARG, "channel");
        CHECK(dma_start(&dev, 0, 256, 0, 1, 0) == DMA_ERR_ARG, "src");
        CHECK(dma_start(&dev, 0, 0, 256, 1, 0) == DMA_ERR_ARG, "dst");
        CHECK(dma_start(&dev, 0, 0, 0, 257, 0) == DMA_ERR_ARG, "len");
    });
    run("busy and timeout", [] {
        CHECK(dma_start(&dev, 0, 0, 128, 100, 0) == DMA_OK, "start");
        CHECK(dma_start(&dev, 0, 0, 128, 1, 0) == DMA_ERR_BUSY, "busy");
        CHECK(dma_wait(&dev, 0, 3) == DMA_ERR_TIMEOUT, "timeout");
        CHECK(dma_wait(&dev, 0, 600) == DMA_OK, "finish");
    });
    run("1000 random single-channel transfers", [] {
        for (int i = 0; i < 1000; i++)
            transfer(rng() % 4, rng() % 256, rng() % 256, rng() % 257, rng() % 2);
    });
    run("200 rounds of four concurrent channels", [] {
        for (int i = 0; i < 200; i++) concurrent();
    });

    top->final();
    delete top;
    std::printf("%d failure(s)\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
