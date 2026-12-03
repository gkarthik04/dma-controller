#include "dma_driver.h"

dma_result_t dma_start(const dma_dev_t *dev, uint32_t src, uint32_t dst,
                       uint32_t len, int irq_enable)
{
    if (src >= DMA_MEM_WORDS || dst >= DMA_MEM_WORDS || len > DMA_MEM_WORDS)
        return DMA_ERR_ARG;   /* would be silently truncated by the hardware */
    if (dev->read_reg(dev->ctx, DMA_REG_STATUS) & DMA_STATUS_BUSY)
        return DMA_ERR_BUSY;

    dev->write_reg(dev->ctx, DMA_REG_SRC, src);
    dev->write_reg(dev->ctx, DMA_REG_DST, dst);
    dev->write_reg(dev->ctx, DMA_REG_LEN, len);
    dev->write_reg(dev->ctx, DMA_REG_CTRL,
                   DMA_CTRL_START | (irq_enable ? DMA_CTRL_IRQ_EN : 0u));
    return DMA_OK;
}

dma_result_t dma_wait(const dma_dev_t *dev, uint32_t max_polls)
{
    for (uint32_t i = 0; i < max_polls; i++) {
        uint32_t status = dev->read_reg(dev->ctx, DMA_REG_STATUS);
        if (status & DMA_STATUS_ERROR)
            return DMA_ERR_RANGE;
        if (status & DMA_STATUS_DONE)
            return DMA_OK;
    }
    return DMA_ERR_TIMEOUT;
}

void dma_clear_status(const dma_dev_t *dev)
{
    dev->write_reg(dev->ctx, DMA_REG_STATUS, DMA_STATUS_DONE | DMA_STATUS_ERROR);
}
