#include "dma_driver.h"

static uint32_t rd(const dma_dev_t *dev, uint32_t ch, uint32_t off)
{
    return dev->read_reg(dev->ctx, DMA_CHANNEL_REG(ch, off));
}

static void wr(const dma_dev_t *dev, uint32_t ch, uint32_t off, uint32_t value)
{
    dev->write_reg(dev->ctx, DMA_CHANNEL_REG(ch, off), value);
}

dma_result_t dma_start(const dma_dev_t *dev, uint32_t ch, uint32_t src,
                       uint32_t dst, uint32_t len, int irq_enable)
{
    if (ch >= DMA_CHANNELS || src >= DMA_MEM_WORDS || dst >= DMA_MEM_WORDS ||
        len > DMA_MEM_WORDS)
        return DMA_ERR_ARG;   /* would be silently truncated by the hardware */
    if (rd(dev, ch, DMA_REG_STATUS) & DMA_STATUS_BUSY)
        return DMA_ERR_BUSY;

    wr(dev, ch, DMA_REG_SRC, src);
    wr(dev, ch, DMA_REG_DST, dst);
    wr(dev, ch, DMA_REG_LEN, len);
    wr(dev, ch, DMA_REG_CTRL,
       DMA_CTRL_START | (irq_enable ? DMA_CTRL_IRQ_EN : 0u));
    return DMA_OK;
}

dma_result_t dma_wait(const dma_dev_t *dev, uint32_t ch, uint32_t max_polls)
{
    if (ch >= DMA_CHANNELS)
        return DMA_ERR_ARG;
    for (uint32_t i = 0; i < max_polls; i++) {
        uint32_t status = rd(dev, ch, DMA_REG_STATUS);
        if (status & DMA_STATUS_ERROR)
            return DMA_ERR_RANGE;
        if (status & DMA_STATUS_DONE)
            return DMA_OK;
    }
    return DMA_ERR_TIMEOUT;
}

void dma_clear_status(const dma_dev_t *dev, uint32_t ch)
{
    if (ch < DMA_CHANNELS)
        wr(dev, ch, DMA_REG_STATUS, DMA_STATUS_DONE | DMA_STATUS_ERROR);
}
