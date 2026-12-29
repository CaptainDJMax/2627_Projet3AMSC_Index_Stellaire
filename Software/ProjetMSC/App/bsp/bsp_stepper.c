#include "bsp/bsp_stepper.h"

#include "motion/motion_axis.h"
#include "tim.h"

#define BSP_STEPPER_TIM_CLK_HZ 100000000UL

typedef struct {
  TIM_HandleTypeDef *htim;
  GPIO_TypeDef      *dir_port;
  uint16_t           dir_pin;
  GPIO_TypeDef      *en_port;
  uint16_t           en_pin;
  bool               running;
  volatile uint16_t  cur_psc;
  volatile uint16_t  cur_arr;
  volatile uint16_t  cur_ccr;
  volatile uint16_t  next_psc;
  volatile uint16_t  next_arr;
  volatile uint16_t  next_ccr;
  bsp_step_cb_t      step_cb;
  void              *step_ctx;
} bsp_axis_hw_t;

static bsp_axis_hw_t s_hw[MOTION_AXIS_COUNT] = {
  [MOTION_AXIS_AZ] = {
    .htim     = &htim8,
    .dir_port = TMC2209_AZ_DIR_GPIO_Output_GPIO_Port,
    .dir_pin  = TMC2209_AZ_DIR_GPIO_Output_Pin,
    .en_port  = TMC2209_AZ_ENABLE_GPIO_Output_GPIO_Port,
    .en_pin   = TMC2209_AZ_ENABLE_GPIO_Output_Pin,
    .running  = false,
    .step_cb  = NULL,
    .step_ctx = NULL
  },
  [MOTION_AXIS_EL] = {
    .htim     = &htim1,
    .dir_port = TMC2209_EL_DIR_GPIO_Output_GPIO_Port,
    .dir_pin  = TMC2209_EL_DIR_GPIO_Output_Pin,
    .en_port  = TMC2209_EL_ENABLE_GPIO_Output_GPIO_Port,
    .en_pin   = TMC2209_EL_ENABLE_GPIO_Output_Pin,
    .running  = false,
    .step_cb  = NULL,
    .step_ctx = NULL
  }
};

static void stop_axis_pwm(bsp_axis_hw_t *hw)
{
  if (hw->running)
  {
    __HAL_TIM_DISABLE_IT(hw->htim, TIM_IT_UPDATE);
    (void)HAL_TIM_PWM_Stop(hw->htim, TIM_CHANNEL_1);
    hw->running = false;
  }
}

void BSP_Stepper_SetEnable(motion_axis_id_t axis, bool enable)
{
  if ((uint32_t)axis >= (uint32_t)MOTION_AXIS_COUNT)
  {
    return;
  }

  bsp_axis_hw_t *hw = &s_hw[axis];
  if (!enable)
  {
    stop_axis_pwm(hw);
    HAL_GPIO_WritePin(hw->en_port, hw->en_pin, GPIO_PIN_SET); /* ENN high = OFF */
  }
  else
  {
    HAL_GPIO_WritePin(hw->en_port, hw->en_pin, GPIO_PIN_RESET); /* ENN low = ON */
  }
}

void BSP_Stepper_ApplyCmd(motion_axis_id_t axis, int8_t dir, double step_freq_hz)
{
  if ((uint32_t)axis >= (uint32_t)MOTION_AXIS_COUNT)
  {
    return;
  }

  bsp_axis_hw_t *hw = &s_hw[axis];
  if ((dir == 0) || (step_freq_hz <= 0.0))
  {
    stop_axis_pwm(hw);
    return;
  }

  uint16_t psc = 0U;
  uint16_t arr = 0U;
  if (!motion_freq_to_timer_arr(step_freq_hz, BSP_STEPPER_TIM_CLK_HZ, &psc, &arr))
  {
    stop_axis_pwm(hw);
    return;
  }

  HAL_GPIO_WritePin(hw->dir_port, hw->dir_pin,
                    (dir > 0) ? GPIO_PIN_SET : GPIO_PIN_RESET);

  /* Fixed ~5 us STEP pulse width so EGR.UG retriggering never chops an active pulse */
  uint32_t pulse_ticks = (5U * (BSP_STEPPER_TIM_CLK_HZ / 1000000UL)) / ((uint32_t)psc + 1U);
  uint32_t max_ccr = ((uint32_t)arr + 1U) / 2U;
  if (max_ccr == 0U)
  {
    max_ccr = 1U;
  }
  if (pulse_ticks == 0U)
  {
    pulse_ticks = 1U;
  }
  if (pulse_ticks > max_ccr)
  {
    pulse_ticks = max_ccr;
  }
  uint16_t ccr = (uint16_t)pulse_ticks;

  uint32_t primask = __get_PRIMASK();
  __disable_irq();

  hw->next_psc = psc;
  hw->next_arr = arr;
  hw->next_ccr = ccr;

  __HAL_TIM_SET_PRESCALER(hw->htim, psc);
  __HAL_TIM_SET_AUTORELOAD(hw->htim, arr);
  __HAL_TIM_SET_COMPARE(hw->htim, TIM_CHANNEL_1, ccr);

  if (!hw->running)
  {
    hw->cur_psc = psc;
    hw->cur_arr = arr;
    hw->cur_ccr = ccr;
    /* URS=1 prevents initial EGR.UG from generating a spurious step-count IRQ */
    hw->htim->Instance->CR1 |= TIM_CR1_URS;
    hw->htim->Instance->EGR = TIM_EGR_UG;
    __HAL_TIM_CLEAR_FLAG(hw->htim, TIM_FLAG_UPDATE);
    (void)HAL_TIM_PWM_Start(hw->htim, TIM_CHANNEL_1);
    __HAL_TIM_ENABLE_IT(hw->htim, TIM_IT_UPDATE);
    hw->running = true;
  }
  else
  {
    uint32_t cnt = hw->htim->Instance->CNT;
    bool uif_pending = ((hw->htim->Instance->SR & TIM_SR_UIF) != 0U);
    if (motion_timer_should_retrigger(cnt, hw->cur_psc, hw->cur_arr, hw->cur_ccr,
                                      psc, arr, uif_pending))
    {
      hw->cur_psc = psc;
      hw->cur_arr = arr;
      hw->cur_ccr = ccr;
      /* URS=0 lets EGR.UG raise UIF so the just-completed pulse is counted (0 lost steps) */
      hw->htim->Instance->CR1 &= ~TIM_CR1_URS;
      hw->htim->Instance->EGR = TIM_EGR_UG;
      hw->htim->Instance->CR1 |= TIM_CR1_URS;
    }
  }

  if (primask == 0U)
  {
    __enable_irq();
  }
}

void BSP_Stepper_RegisterStepCallback(motion_axis_id_t axis,
                                      bsp_step_cb_t cb,
                                      void *ctx)
{
  if ((uint32_t)axis >= (uint32_t)MOTION_AXIS_COUNT)
  {
    return;
  }
  s_hw[axis].step_cb = cb;
  s_hw[axis].step_ctx = ctx;
}

void BSP_Stepper_OnTimerUpdate(TIM_HandleTypeDef *htim)
{
  if (htim == NULL)
  {
    return;
  }

  for (uint32_t i = 0U; i < (uint32_t)MOTION_AXIS_COUNT; i++)
  {
    if (htim == s_hw[i].htim)
    {
      s_hw[i].cur_psc = s_hw[i].next_psc;
      s_hw[i].cur_arr = s_hw[i].next_arr;
      s_hw[i].cur_ccr = s_hw[i].next_ccr;
      if (s_hw[i].step_cb != NULL)
      {
        s_hw[i].step_cb(s_hw[i].step_ctx);
      }
      return;
    }
  }
}
