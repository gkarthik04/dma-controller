// C++ reference model of the DMA controller's effect on memory.
#pragma once
#include <array>
#include <cstdint>

using Memory = std::array<uint32_t, 256>;

// Returns false (memory untouched) if the transfer runs past the end of memory.
inline bool dma_model(Memory &mem, uint32_t src, uint32_t dst, uint32_t len) {
    if (src + len > mem.size() || dst + len > mem.size()) return false;
    for (uint32_t i = 0; i < len; i++) mem[dst + i] = mem[src + i];
    return true;
}
