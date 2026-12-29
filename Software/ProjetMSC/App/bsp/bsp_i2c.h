#ifndef BSP_I2C_H
#define BSP_I2C_H

#include "drivers/i2c_bus.h"
#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Return the i2c_bus_t adapter bound to I2C1 (IMU-M / BNO055 base).
 */
const i2c_bus_t *BSP_I2C_GetBus1(void);

/**
 * @brief Return the i2c_bus_t adapter bound to I2C2 (PCB_Fils: IMU-F + MCP23008).
 */
const i2c_bus_t *BSP_I2C_GetBus2(void);

/**
 * @brief Recover a stuck I2C bus (9 SCL clock pulses + STOP + re-init).
 */
void BSP_I2C_RecoverBus(I2C_HandleTypeDef *hi2c);

#ifdef __cplusplus
}
#endif

#endif /* BSP_I2C_H */
