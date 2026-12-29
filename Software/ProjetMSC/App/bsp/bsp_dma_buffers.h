#ifndef BSP_DMA_BUFFERS_H
#define BSP_DMA_BUFFERS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DMA_BUF_ALIGNED __attribute__((section(".dma_buf"), aligned(32)))

#define UART5_RX_DMA_BUF_SIZE 512U
#define UART7_RX_DMA_BUF_SIZE 1024U
#define UART7_TX_DMA_BUF_SIZE 512U
#define UART9_TX_DMA_BUF_SIZE 512U

extern uint8_t g_uart5_rx_dma_buf[UART5_RX_DMA_BUF_SIZE];
extern uint8_t g_uart7_rx_dma_buf[UART7_RX_DMA_BUF_SIZE];
extern uint8_t g_uart7_tx_dma_buf[UART7_TX_DMA_BUF_SIZE];
extern uint8_t g_uart9_tx_dma_buf[UART9_TX_DMA_BUF_SIZE];

#ifdef __cplusplus
}
#endif

#endif /* BSP_DMA_BUFFERS_H */
