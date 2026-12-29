#ifndef BSP_TMC_UART_H
#define BSP_TMC_UART_H

#include "drivers/tmc2209.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Return single-wire UART bus adapter for AZ TMC2209 (USART1).
 */
const tmc2209_bus_t *BSP_TmcUart_GetAzBus(void);

/**
 * @brief Return single-wire UART bus adapter for EL TMC2209 (USART3).
 */
const tmc2209_bus_t *BSP_TmcUart_GetElBus(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_TMC_UART_H */
