#ifndef BSP_STEPPER_H
#define BSP_STEPPER_H

#include <stdbool.h>
#include <stdint.h>

#include "main.h"
#include "motion/mech_config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*bsp_step_cb_t)(void *ctx);

/**
 * @brief Enable or disable the TMC2209 power stage (ENN is active-low).
 *        Disabling also halts PWM output immediately.
 */
void BSP_Stepper_SetEnable(motion_axis_id_t axis, bool enable);

/**
 * @brief Apply direction and STEP pulse frequency on TIM8 (AZ) or TIM1 (EL).
 *        Uses dynamic (PSC, ARR) with ARPE=1 and URS=1 for glitch-free ramps.
 */
void BSP_Stepper_ApplyCmd(motion_axis_id_t axis, int8_t dir, double step_freq_hz);

/**
 * @brief Register ISR callback fired on every generated STEP pulse.
 */
void BSP_Stepper_RegisterStepCallback(motion_axis_id_t axis,
                                      bsp_step_cb_t cb,
                                      void *ctx);

/**
 * @brief Dispatch TIM1/TIM8 update events from HAL_TIM_PeriodElapsedCallback().
 */
void BSP_Stepper_OnTimerUpdate(TIM_HandleTypeDef *htim);

#ifdef __cplusplus
}
#endif

#endif /* BSP_STEPPER_H */
