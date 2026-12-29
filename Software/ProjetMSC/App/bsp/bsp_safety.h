#ifndef BSP_SAFETY_H
#define BSP_SAFETY_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Immediately disable both TMC2209 power stages (ENN = HIGH) and
 *        stop TIM1/TIM8 PWM outputs via direct register access.
 *        Safe to call from HardFault/Fault ISRs without HAL state.
 */
void BSP_EmergencyMotorCutoff(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_SAFETY_H */
