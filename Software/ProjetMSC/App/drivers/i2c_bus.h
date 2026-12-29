#ifndef I2C_BUS_H
#define I2C_BUS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  I2C_BUS_OK = 0,
  I2C_BUS_ERR_NACK,
  I2C_BUS_ERR_TIMEOUT,
  I2C_BUS_ERR_BUS,
  I2C_BUS_ERR_PARAM
} i2c_bus_status_t;

/**
 * @brief Hardware-independent 7-bit I2C register bus interface.
 */
typedef struct {
  void *ctx;
  i2c_bus_status_t (*mem_read)(void *ctx, uint8_t addr7, uint8_t reg,
                               uint8_t *buf, size_t len, uint32_t timeout_ms);
  i2c_bus_status_t (*mem_write)(void *ctx, uint8_t addr7, uint8_t reg,
                                const uint8_t *buf, size_t len, uint32_t timeout_ms);
  void (*delay_ms)(void *ctx, uint32_t ms);
} i2c_bus_t;

#ifdef __cplusplus
}
#endif

#endif /* I2C_BUS_H */
