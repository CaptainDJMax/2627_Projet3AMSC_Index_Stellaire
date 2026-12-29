#ifndef BSP_UART_DMA_H
#define BSP_UART_DMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "main.h"
#include "task.h"

#ifdef __cplusplus
extern "C" {
#endif

void BSP_UartDma_Init(void);

HAL_StatusTypeDef BSP_UartDma_StartUart5Rx(TaskHandle_t owner);
HAL_StatusTypeDef BSP_UartDma_StartUart7Rx(TaskHandle_t owner);
HAL_StatusTypeDef BSP_UartDma_StartUart9Rx(TaskHandle_t owner);

size_t BSP_UartDma_ReadUart5(uint8_t *dst, size_t max_len);
size_t BSP_UartDma_ReadUart7(uint8_t *dst, size_t max_len);
size_t BSP_UartDma_ReadUart9(uint8_t *dst, size_t max_len);

bool BSP_UartDma_SendUart7(const uint8_t *data, size_t len, uint32_t timeout_ms);
bool BSP_UartDma_SendUart9(const uint8_t *data, size_t len, uint32_t timeout_ms);
bool BSP_UartDma_PrintUart9(const char *msg, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* BSP_UART_DMA_H */
