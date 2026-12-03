"""Reference model: what the memory and status should be after a transfer."""
MEM_WORDS = 256


def dma_model(mem, src, dst, length):
    """Return (new_memory, done, error). Copies word by word, lowest address first."""
    out = list(mem)
    if src + length > MEM_WORDS or dst + length > MEM_WORDS:
        return out, False, True
    for i in range(length):
        out[dst + i] = out[src + i]
    return out, True, False
