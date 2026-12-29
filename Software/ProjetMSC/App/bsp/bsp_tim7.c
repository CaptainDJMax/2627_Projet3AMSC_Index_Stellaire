#include "bsp/bsp_tim7.h"

#include "bsp/bsp_safety.h"

TIM_HandleTypeDef htim7;

static volatile uint32_t s_tim7_ticks = 0U;
static volatile uint32_t s_fault_diag_mask = 0U;
static bsp_tim7_cb_t     s_tick_cb = NULL;
static void             *s_tick_ctx = NULL;

void BSP_TIM7_RegisterCallback(bsp_tim7_cb_t cb, void *ctx)
{
  s_tick_cb = cb;
  s_tick_ctx = ctx;
}

HAL_StatusTypeDef BSP_TIM7_Init(void)
{
  __HAL_RCC_TIM7_CLK_ENABLE();

  /* APB1 timer clock = 100 MHz -> (99 + 1) = 1 MHz -> (999 + 1) = 1 kHz */
  htim7.Instance = TIM7;
  htim7.Init.Prescaler = 99U;
  htim7.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim7.Init.Period = 999U;
  htim7.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;

  HAL_StatusTypeDef status = HAL_TIM_Base_Init(&htim7);
  if (status != HAL_OK)
  {
    return status;
  }

  HAL_NVIC_SetPriority(TIM7_IRQn, 5U, 0U);
  HAL_NVIC_EnableIRQ(TIM7_IRQn);

  return HAL_TIM_Base_Start_IT(&htim7);
}

void BSP_TIM7_OnTick1kHz(void)
{
  s_tim7_ticks++;

  /* Symmetric 1 kHz DIAG polling (PG2 shares EXTI2 with PE2 / IMU-M) */
  uint32_t fault = 0U;
  if ((TMC2209_AZ_DIAG_GPIO_Input_GPIO_Port->IDR & TMC2209_AZ_DIAG_GPIO_Input_Pin) != 0U)
  {
    fault |= BSP_DIAG_FAULT_AZ_BIT;
  }
  if ((TMC2209_EL_DIAG_GPIO_Input_GPIO_Port->IDR & TMC2209_EL_DIAG_GPIO_Input_Pin) != 0U)
  {
    fault |= BSP_DIAG_FAULT_EL_BIT;
  }

  if (fault != 0U)
  {
    BSP_EmergencyMotorCutoff();
    s_fault_diag_mask |= fault;
  }

  if (s_tick_cb != NULL)
  {
    s_tick_cb(s_tick_ctx);
  }
}

uint32_t BSP_TIM7_GetTickCount(void)
{
  return s_tim7_ticks;
}

uint32_t BSP_TIM7_GetDiagFaultMask(void)
{
  return s_fault_diag_mask;
}

void BSP_TIM7_ClearDiagFaultMask(void)
{
  s_fault_diag_mask = 0U;
}

void TIM7_IRQHandler(void)
{
  if (__HAL_TIM_GET_FLAG(&htim7, TIM_FLAG_UPDATE) != RESET)
  {
    if (__HAL_TIM_GET_IT_SOURCE(&htim7, TIM_IT_UPDATE) != RESET)
    {
      HAL_TIM_IRQHandler(&htim7);
      BSP_TIM7_OnTick1kHz();
    }
  }
}
