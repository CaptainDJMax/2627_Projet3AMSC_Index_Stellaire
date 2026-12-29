#include "bsp/bsp_dma_buffers.h"

DMA_BUF_ALIGNED uint8_t g_uart5_rx_dma_buf[UART5_RX_DMA_BUF_SIZE];
DMA_BUF_ALIGNED uint8_t g_uart7_rx_dma_buf[UART7_RX_DMA_BUF_SIZE];
DMA_BUF_ALIGNED uint8_t g_uart7_tx_dma_buf[UART7_TX_DMA_BUF_SIZE];
DMA_BUF_ALIGNED uint8_t g_uart9_tx_dma_buf[UART9_TX_DMA_BUF_SIZE];
