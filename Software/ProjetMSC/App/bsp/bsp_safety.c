#include "bsp/bsp_safety.h"

#include "FreeRTOS.h"
#include "main.h"
#include "task.h"

void BSP_EmergencyMotorCutoff(void)
{
  /* Disable TMC2209 power stages (ENN is active-low -> write HIGH via BSRR) */
  GPIOG->BSRR = (uint32_t)TMC2209_AZ_ENABLE_GPIO_Output_Pin;
  GPIOE->BSRR = (uint32_t)TMC2209_EL_ENABLE_GPIO_Output_Pin;

  /* Immediately cut timer PWM outputs and halt counters */
  TIM1->BDTR &= ~TIM_BDTR_MOE;
  TIM8->BDTR &= ~TIM_BDTR_MOE;
  TIM1->CR1 &= ~TIM_CR1_CEN;
  TIM8->CR1 &= ~TIM_CR1_CEN;
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
  (void)xTask;
  (void)pcTaskName;

  BSP_EmergencyMotorCutoff();
  taskDISABLE_INTERRUPTS();
  for (;;)
  {
  }
}
