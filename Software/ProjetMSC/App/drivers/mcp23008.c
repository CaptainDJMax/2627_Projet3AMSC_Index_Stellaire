#include "drivers/mcp23008.h"

#include <stddef.h>

#define MCP23008_DEFAULT_TIMEOUT_MS 50U
/* GP0 (3V3_ENN) and GP1 (5V_ENN) outputs, GP2..GP7 inputs */
#define MCP23008_IODIR_PCB_FILS     0xFCU

mcp23008_status_t mcp23008_init(mcp23008_dev_t *dev,
                                const i2c_bus_t *bus,
                                uint8_t addr7)
{
  if ((dev == NULL) || (bus == NULL) ||
      (bus->mem_read == NULL) || (bus->mem_write == NULL))
  {
    return MCP23008_ERR_PARAM;
  }

  dev->bus = bus;
  dev->addr7 = addr7;
  dev->olat_cache = 0x00U;
  dev->timeout_ms = MCP23008_DEFAULT_TIMEOUT_MS;
  dev->present = false;

  /* Write OLAT = 0x00 BEFORE configuring GP0/GP1 as outputs */
  uint8_t olat = 0x00U;
  i2c_bus_status_t st = bus->mem_write(bus->ctx, addr7, MCP23008_REG_OLAT,
                                       &olat, 1U, dev->timeout_ms);
  if (st == I2C_BUS_ERR_NACK)
  {
    return MCP23008_ERR_ABSENT;
  }
  if (st != I2C_BUS_OK)
  {
    return MCP23008_ERR_BUS;
  }

  uint8_t iodir = MCP23008_IODIR_PCB_FILS;
  st = bus->mem_write(bus->ctx, addr7, MCP23008_REG_IODIR,
                      &iodir, 1U, dev->timeout_ms);
  if (st == I2C_BUS_ERR_NACK)
  {
    return MCP23008_ERR_ABSENT;
  }
  if (st != I2C_BUS_OK)
  {
    return MCP23008_ERR_BUS;
  }

  dev->olat_cache = olat;
  dev->present = true;
  return MCP23008_OK;
}

mcp23008_status_t mcp23008_set_tip_power(mcp23008_dev_t *dev,
                                         bool en_3v3,
                                         bool en_5v)
{
  if (dev == NULL)
  {
    return MCP23008_ERR_PARAM;
  }
  if (!dev->present || (dev->bus == NULL) || (dev->bus->mem_write == NULL))
  {
    return MCP23008_ERR_ABSENT;
  }

  uint8_t olat = (uint8_t)(dev->olat_cache & ~(MCP23008_PIN_3V3_ENN | MCP23008_PIN_5V_ENN));
  if (en_3v3)
  {
    olat |= MCP23008_PIN_3V3_ENN;
  }
  if (en_5v)
  {
    olat |= MCP23008_PIN_5V_ENN;
  }

  i2c_bus_status_t st = dev->bus->mem_write(dev->bus->ctx, dev->addr7,
                                            MCP23008_REG_OLAT, &olat, 1U,
                                            dev->timeout_ms);
  if (st == I2C_BUS_ERR_NACK)
  {
    dev->present = false;
    return MCP23008_ERR_ABSENT;
  }
  if (st != I2C_BUS_OK)
  {
    return MCP23008_ERR_BUS;
  }

  dev->olat_cache = olat;
  return MCP23008_OK;
}

mcp23008_status_t mcp23008_read_gpio(mcp23008_dev_t *dev, uint8_t *val)
{
  if ((dev == NULL) || (val == NULL))
  {
    return MCP23008_ERR_PARAM;
  }
  if (!dev->present || (dev->bus == NULL) || (dev->bus->mem_read == NULL))
  {
    return MCP23008_ERR_ABSENT;
  }

  i2c_bus_status_t st = dev->bus->mem_read(dev->bus->ctx, dev->addr7,
                                           MCP23008_REG_GPIO, val, 1U,
                                           dev->timeout_ms);
  if (st == I2C_BUS_ERR_NACK)
  {
    dev->present = false;
    return MCP23008_ERR_ABSENT;
  }
  return (st == I2C_BUS_OK) ? MCP23008_OK : MCP23008_ERR_BUS;
}
