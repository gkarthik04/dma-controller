#!/bin/sh
# Needs Verilator and a C/C++ compiler (Linux, macOS or WSL).
set -e
cd "$(dirname "$0")"
mkdir -p build/c
gcc -std=c99 -Wall -Wextra -Werror -c sw/dma_driver.c -o build/c/dma_driver.o
verilator --cc --exe --build --public-flat-rw -Wno-fatal --top-module top \
    -Mdir build/c/obj -CFLAGS "-I$PWD/sw" \
    rtl/top.v rtl/dma.v rtl/rr_arbiter.v rtl/ram.v "$PWD/sw/test_main.cpp" "$PWD/build/c/dma_driver.o"
./build/c/obj/Vtop
