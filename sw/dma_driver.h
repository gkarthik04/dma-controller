/* Register-level driver for the DMA controller. No OS or library calls:
 * the platform supplies how a register is read and written. */
#ifndef DMA_DRIVER_H
#define DMA_DRIVER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { DMA_REG_SRC, DMA_REG_DST, DMA_REG_LEN, DMA_REG_CTRL, DMA_REG_STATUS };

#define DMA_CTRL_START   (1u << 0)
#define DMA_CTRL_IRQ_EN  (1u << 1)
#define DMA_STATUS_BUSY  (1u << 0)
#define DMA_STATUS_DONE  (1u << 1)
#define DMA_STATUS_ERROR (1u << 2)
#define DMA_MEM_WORDS    256u

typedef enum {
    DMA_OK = 0,
    DMA_ERR_ARG = -1,     /* value does not fit in the register */
    DMA_ERR_BUSY = -2,    /* a transfer is already running */
    DMA_ERR_RANGE = -3,   /* hardware rejected the address range */
    DMA_ERR_TIMEOUT = -4
} dma_result_t;

typedef struct {
    uint32_t (*read_reg)(void *ctx, uint32_t reg);
    void (*write_reg)(void *ctx, uint32_t reg, uint32_t value);
    void *ctx;
} dma_dev_t;

dma_result_t dma_start(const dma_dev_t *dev, uint32_t src, uint32_t dst,
                       uint32_t len, int irq_enable);
dma_result_t dma_wait(const dma_dev_t *dev, uint32_t max_polls);
void dma_clear_status(const dma_dev_t *dev);

#ifdef __cplusplus
}
#endif
#endif
