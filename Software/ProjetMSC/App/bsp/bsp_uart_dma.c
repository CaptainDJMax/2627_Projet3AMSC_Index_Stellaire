#include "bsp/bsp_uart_dma.h"

#include <string.h>

#include "bsp/bsp_dma_buffers.h"
#include "semphr.h"
#include "usart.h"

#define UART9_RX_RING_SIZE 128U

static TaskHandle_t volatile s_u5_owner = NULL;
static TaskHandle_t volatile s_u7_owner = NULL;
static TaskHandle_t volatile s_u9_owner = NULL;

static size_t s_u5_rd = 0U;
static size_t s_u7_rd = 0U;

static uint8_t           s_u9_rx_byte = 0U;
static uint8_t           s_u9_ring[UART9_RX_RING_SIZE];
static volatile uint16_t s_u9_head = 0U;
static volatile uint16_t s_u9_tail = 0U;

static SemaphoreHandle_t s_u7_tx_done = NULL;
static StaticSemaphore_t s_u7_tx_sem_ctrl;

static SemaphoreHandle_t s_u9_tx_done = NULL;
static StaticSemaphore_t s_u9_tx_sem_ctrl;

void BSP_UartDma_Init(void)
{
  s_u7_tx_done = xSemaphoreCreateBinaryStatic(&s_u7_tx_sem_ctrl);
  s_u9_tx_done = xSemaphoreCreateBinaryStatic(&s_u9_tx_sem_ctrl);
  (void)xSemaphoreGive(s_u7_tx_done);
  (void)xSemaphoreGive(s_u9_tx_done);
}

HAL_StatusTypeDef BSP_UartDma_StartUart5Rx(TaskHandle_t owner)
{
  s_u5_owner = owner;
  s_u5_rd = 0U;
  return HAL_UARTEx_ReceiveToIdle_DMA(&huart5, g_uart5_rx_dma_buf, UART5_RX_DMA_BUF_SIZE);
}

HAL_StatusTypeDef BSP_UartDma_StartUart7Rx(TaskHandle_t owner)
{
  s_u7_owner = owner;
  s_u7_rd = 0U;
  return HAL_UARTEx_ReceiveToIdle_DMA(&huart7, g_uart7_rx_dma_buf, UART7_RX_DMA_BUF_SIZE);
}

HAL_StatusTypeDef BSP_UartDma_StartUart9Rx(TaskHandle_t owner)
{
  s_u9_owner = owner;
  s_u9_head = 0U;
  s_u9_tail = 0U;
  return HAL_UART_Receive_IT(&huart9, &s_u9_rx_byte, 1U);
}

static size_t drain_dma_ring(UART_HandleTypeDef *huart,
                             const uint8_t *buf,
                             size_t buf_size,
                             size_t *rd_idx,
                             uint8_t *dst,
                             size_t max_len)
{
  if ((huart->hdmarx == NULL) || (dst == NULL) || (max_len == 0U))
  {
    return 0U;
  }

  size_t wr = buf_size - (size_t)__HAL_DMA_GET_COUNTER(huart->hdmarx);
  if (wr >= buf_size)
  {
    wr = 0U;
  }

  size_t copied = 0U;
  size_t rd = *rd_idx;
  while ((rd != wr) && (copied < max_len))
  {
    dst[copied++] = buf[rd++];
    if (rd >= buf_size)
    {
      rd = 0U;
    }
  }
  *rd_idx = rd;
  return copied;
}

size_t BSP_UartDma_ReadUart5(uint8_t *dst, size_t max_len)
{
  return drain_dma_ring(&huart5, g_uart5_rx_dma_buf, UART5_RX_DMA_BUF_SIZE,
                        &s_u5_rd, dst, max_len);
}

size_t BSP_UartDma_ReadUart7(uint8_t *dst, size_t max_len)
{
  return drain_dma_ring(&huart7, g_uart7_rx_dma_buf, UART7_RX_DMA_BUF_SIZE,
                        &s_u7_rd, dst, max_len);
}

size_t BSP_UartDma_ReadUart9(uint8_t *dst, size_t max_len)
{
  if ((dst == NULL) || (max_len == 0U))
  {
    return 0U;
  }

  size_t copied = 0U;
  while ((s_u9_tail != s_u9_head) && (copied < max_len))
  {
    dst[copied++] = s_u9_ring[s_u9_tail];
    s_u9_tail = (uint16_t)((s_u9_tail + 1U) % UART9_RX_RING_SIZE);
  }
  return copied;
}

static bool send_dma(UART_HandleTypeDef *huart,
                     uint8_t *dma_buf,
                     size_t dma_buf_size,
                     SemaphoreHandle_t done_sem,
                     const uint8_t *data,
                     size_t len,
                     uint32_t timeout_ms)
{
  if ((data == NULL) || (len == 0U) || (len > dma_buf_size) || (done_sem == NULL))
  {
    return false;
  }

  if (xSemaphoreTake(done_sem, pdMS_TO_TICKS(timeout_ms)) != pdTRUE)
  {
    return false;
  }

  memcpy(dma_buf, data, len);
  if (HAL_UART_Transmit_DMA(huart, dma_buf, (uint16_t)len) != HAL_OK)
  {
    (void)xSemaphoreGive(done_sem);
    return false;
  }
  return true;
}

bool BSP_UartDma_SendUart7(const uint8_t *data, size_t len, uint32_t timeout_ms)
{
  return send_dma(&huart7, g_uart7_tx_dma_buf, UART7_TX_DMA_BUF_SIZE,
                  s_u7_tx_done, data, len, timeout_ms);
}

bool BSP_UartDma_SendUart9(const uint8_t *data, size_t len, uint32_t timeout_ms)
{
  if ((data == NULL) || (len == 0U))
  {
    return false;
  }

  size_t offset = 0U;
  while (offset < len)
  {
    size_t chunk = len - offset;
    if (chunk > UART9_TX_DMA_BUF_SIZE)
    {
      chunk = UART9_TX_DMA_BUF_SIZE;
    }
    if (!send_dma(&huart9, g_uart9_tx_dma_buf, UART9_TX_DMA_BUF_SIZE,
                  s_u9_tx_done, data + offset, chunk, timeout_ms))
    {
      return false;
    }
    offset += chunk;
  }
  return true;
}

bool BSP_UartDma_PrintUart9(const char *msg, uint32_t timeout_ms)
{
  if (msg == NULL)
  {
    return false;
  }
  size_t len = strlen(msg);
  return BSP_UartDma_SendUart9((const uint8_t *)msg, len, timeout_ms);
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
  (void)Size;
  BaseType_t hpw = pdFALSE;

  if ((huart->Instance == UART5) && (s_u5_owner != NULL))
  {
    vTaskNotifyGiveFromISR(s_u5_owner, &hpw);
    portYIELD_FROM_ISR(hpw);
  }
  else if ((huart->Instance == UART7) && (s_u7_owner != NULL))
  {
    vTaskNotifyGiveFromISR(s_u7_owner, &hpw);
    portYIELD_FROM_ISR(hpw);
  }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == UART9)
  {
    uint16_t next = (uint16_t)((s_u9_head + 1U) % UART9_RX_RING_SIZE);
    if (next != s_u9_tail)
    {
      s_u9_ring[s_u9_head] = s_u9_rx_byte;
      s_u9_head = next;
    }
    (void)HAL_UART_Receive_IT(&huart9, &s_u9_rx_byte, 1U);

    if (s_u9_owner != NULL)
    {
      BaseType_t hpw = pdFALSE;
      vTaskNotifyGiveFromISR(s_u9_owner, &hpw);
      portYIELD_FROM_ISR(hpw);
    }
  }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  BaseType_t hpw = pdFALSE;
  if ((huart->Instance == UART7) && (s_u7_tx_done != NULL))
  {
    (void)xSemaphoreGiveFromISR(s_u7_tx_done, &hpw);
    portYIELD_FROM_ISR(hpw);
  }
  else if ((huart->Instance == UART9) && (s_u9_tx_done != NULL))
  {
    (void)xSemaphoreGiveFromISR(s_u9_tx_done, &hpw);
    portYIELD_FROM_ISR(hpw);
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  __HAL_UART_CLEAR_OREFLAG(huart);
  __HAL_UART_CLEAR_FEFLAG(huart);
  __HAL_UART_CLEAR_NEFLAG(huart);

  if (huart->Instance == UART5)
  {
    s_u5_rd = 0U;
    (void)HAL_UARTEx_ReceiveToIdle_DMA(&huart5, g_uart5_rx_dma_buf, UART5_RX_DMA_BUF_SIZE);
  }
  else if (huart->Instance == UART7)
  {
    s_u7_rd = 0U;
    (void)HAL_UARTEx_ReceiveToIdle_DMA(&huart7, g_uart7_rx_dma_buf, UART7_RX_DMA_BUF_SIZE);
  }
  else if (huart->Instance == UART9)
  {
    (void)HAL_UART_Receive_IT(&huart9, &s_u9_rx_byte, 1U);
  }
}
