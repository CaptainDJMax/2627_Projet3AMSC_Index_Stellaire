#ifndef BSP_TIM7_H
#define BSP_TIM7_H

#include <stdint.h>
#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_DIAG_FAULT_AZ_BIT (1U << 0)
#define BSP_DIAG_FAULT_EL_BIT (1U << 1)

typedef void (*bsp_tim7_cb_t)(void *ctx);

/**
 * @brief Register optional 1 kHz callback invoked from TIM7_IRQHandler.
 */
void BSP_TIM7_RegisterCallback(bsp_tim7_cb_t cb, void *ctx);

/**
 * @brief Initialize and start TIM7 at 1 kHz (APB1 timer clock = 100 MHz).
 *        Also polls TMC2209 DIAG pins (PG2, PE15) at 1 kHz.
 */
HAL_StatusTypeDef BSP_TIM7_Init(void);

/**
 * @brief 1 kHz hook executed from TIM7_IRQHandler.
 */
void BSP_TIM7_OnTick1kHz(void);

/**
 * @brief Return monotonic 1 kHz tick count.
 */
uint32_t BSP_TIM7_GetTickCount(void);

/**
 * @brief Return latched DIAG fault bitmask (BSP_DIAG_FAULT_*).
 */
uint32_t BSP_TIM7_GetDiagFaultMask(void);

/**
 * @brief Clear latched DIAG fault bitmask after explicit fault handling.
 */
void BSP_TIM7_ClearDiagFaultMask(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_TIM7_H */
