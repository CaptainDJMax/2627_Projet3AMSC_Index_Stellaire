#include "bsp/bsp_tmc_uart.h"

#include "main.h"
#include "usart.h"

static void busy_delay_us(uint32_t us)
{
  /* Rough loop at 200 MHz CPU clock */
  volatile uint32_t count = us * 40U;
  while (count > 0U)
  {
    count--;
  }
}

static int bsp_tmc_transfer(void *ctx,
                            const uint8_t *tx, size_t tx_len,
                            uint8_t *rx, size_t rx_len,
                            uint32_t timeout_ms)
{
  if ((ctx == NULL) || (tx == NULL) || (tx_len == 0U))
  {
    return -1;
  }

  UART_HandleTypeDef *huart = (UART_HandleTypeDef *)ctx;

  /* Purge residual flags and bytes */
  __HAL_UART_CLEAR_OREFLAG(huart);
  __HAL_UART_CLEAR_FEFLAG(huart);
  __HAL_UART_CLEAR_NEFLAG(huart);
  while (__HAL_UART_GET_FLAG(huart, UART_FLAG_RXNE) != RESET)
  {
    (void)huart->Instance->RDR;
  }

  /* Mute RX during TX to ignore echo on the 1-wire PDN_UART bus (R10/R18 = 1k) */
  CLEAR_BIT(huart->Instance->CR1, USART_CR1_RE);
  HAL_StatusTypeDef st = HAL_UART_Transmit(huart, (const uint8_t *)tx,
                                           (uint16_t)tx_len, timeout_ms);
  SET_BIT(huart->Instance->CR1, USART_CR1_RE);

  /* Wait briefly for receiver enable ack, then flush any echo/glitch byte */
  uint32_t guard = 2000U;
  while (((huart->Instance->ISR & USART_ISR_REACK) == 0U) && (guard > 0U))
  {
    guard--;
  }
  __HAL_UART_CLEAR_OREFLAG(huart);
  __HAL_UART_CLEAR_FEFLAG(huart);
  __HAL_UART_CLEAR_NEFLAG(huart);
  huart->Instance->RQR = USART_RQR_RXFRQ;

  if (st != HAL_OK)
  {
    busy_delay_us(200U);
    return -1;
  }

  int ret = 0;
  if ((rx != NULL) && (rx_len > 0U))
  {
    st = HAL_UART_Receive(huart, rx, (uint16_t)rx_len, timeout_ms);
    if (st != HAL_OK)
    {
      ret = -1;
    }
  }

  /* Inter-frame gap >= 8 bit-times (~23 bit-times at 115200 bps) */
  busy_delay_us(200U);
  return ret;
}

static const tmc2209_bus_t s_az_bus = {
  .ctx      = &huart1,
  .transfer = bsp_tmc_transfer
};

static const tmc2209_bus_t s_el_bus = {
  .ctx      = &huart3,
  .transfer = bsp_tmc_transfer
};

const tmc2209_bus_t *BSP_TmcUart_GetAzBus(void)
{
  return &s_az_bus;
}

const tmc2209_bus_t *BSP_TmcUart_GetElBus(void)
{
  return &s_el_bus;
}
