#ifndef MCP23008_H
#define MCP23008_H

#include <stdbool.h>
#include <stdint.h>

#include "drivers/i2c_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MCP23008_I2C_ADDR_DEFAULT 0x20U /* A2=A1=A0=GND on PCB_Fils */

#define MCP23008_REG_IODIR        0x00U
#define MCP23008_REG_GPIO         0x09U
#define MCP23008_REG_OLAT         0x0AU

/* PCB_Fils tip load switches (TPS22918DBVR, active HIGH) */
#define MCP23008_PIN_3V3_ENN      (1U << 0)
#define MCP23008_PIN_5V_ENN       (1U << 1)

typedef enum {
  MCP23008_OK = 0,
  MCP23008_ERR_PARAM,
  MCP23008_ERR_ABSENT,
  MCP23008_ERR_BUS
} mcp23008_status_t;

typedef struct {
  const i2c_bus_t *bus;
  uint8_t  addr7;
  uint8_t  olat_cache;
  uint32_t timeout_ms;
  bool     present;
} mcp23008_dev_t;

/**
 * @brief Initialize MCP23008 on PCB_Fils. Writes OLAT=0x00 BEFORE IODIR=0xFC
 *        so both tip power rails (+3V3 ENN, +5V ENN) turn OFF cleanly.
 *        If the chip NACKs (PCB_Fils unplugged), dev->present is set to false.
 */
mcp23008_status_t mcp23008_init(mcp23008_dev_t *dev,
                                const i2c_bus_t *bus,
                                uint8_t addr7);

mcp23008_status_t mcp23008_set_tip_power(mcp23008_dev_t *dev,
                                         bool en_3v3,
                                         bool en_5v);

mcp23008_status_t mcp23008_read_gpio(mcp23008_dev_t *dev, uint8_t *val);

#ifdef __cplusplus
}
#endif

#endif /* MCP23008_H */
