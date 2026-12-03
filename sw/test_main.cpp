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

static uint32_t bus_read(void *, uint32_t reg) {
    top->reg_addr = reg;
    tick();
    return top->reg_rdata;
}

static void bus_write(void *, uint32_t reg, uint32_t value) {
    top->reg_addr = reg;
    top->reg_wdata = value;
    top->reg_we = 1;
    tick();
    top->reg_we = 0;
}

static const dma_dev_t dev = {bus_read, bus_write, nullptr};

static void reset() {
    top->reg_we = 0;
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

static void transfer(uint32_t src, uint32_t dst, uint32_t len, bool use_irq) {
    Memory expected = fill_memory();
    bool ok = dma_model(expected, src, dst, len);
    CHECK(dma_start(&dev, src, dst, len, use_irq) == DMA_OK, "start");
    if (use_irq && ok) {
        for (int i = 0; i < 600 && !top->irq; i++) tick();
        CHECK(top->irq, "interrupt not raised");
    }
    CHECK(dma_wait(&dev, 600) == (ok ? DMA_OK : DMA_ERR_RANGE), "result code");
    CHECK(memory_equals(expected), "memory differs from model");
    dma_clear_status(&dev);
    CHECK(bus_read(nullptr, DMA_REG_STATUS) == 0, "status not cleared");
    CHECK(!top->irq, "interrupt not cleared");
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

    run("polled copy", [] { transfer(0, 128, 16, false); });
    run("interrupt-driven copy", [] { transfer(8, 100, 32, true); });
    run("boundaries", [] {
        transfer(0, 0, 0, false); transfer(0, 0, 256, false);
        transfer(255, 0, 1, false); transfer(250, 0, 10, false);
        transfer(0, 250, 10, false);
    });
    run("driver rejects bad arguments", [] {
        CHECK(dma_start(&dev, 256, 0, 1, 0) == DMA_ERR_ARG, "src");
        CHECK(dma_start(&dev, 0, 256, 1, 0) == DMA_ERR_ARG, "dst");
        CHECK(dma_start(&dev, 0, 0, 257, 0) == DMA_ERR_ARG, "len");
    });
    run("busy and timeout", [] {
        CHECK(dma_start(&dev, 0, 128, 100, 0) == DMA_OK, "start");
        CHECK(dma_start(&dev, 0, 128, 1, 0) == DMA_ERR_BUSY, "busy");
        CHECK(dma_wait(&dev, 3) == DMA_ERR_TIMEOUT, "timeout");
        CHECK(dma_wait(&dev, 600) == DMA_OK, "finish");
    });
    run("1000 random transfers", [] {
        for (int i = 0; i < 1000; i++)
            transfer(rng() % 256, rng() % 256, rng() % 257, rng() % 2);
    });

    top->final();
    delete top;
    std::printf("%d failure(s)\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
