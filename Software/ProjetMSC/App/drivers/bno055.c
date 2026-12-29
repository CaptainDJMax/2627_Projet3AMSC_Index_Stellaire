#include "drivers/bno055.h"

#include <math.h>
#include <stddef.h>

#define BNO055_DEFAULT_TIMEOUT_MS 50U
#define BNO055_MODE_SWITCH_MS     20U
#define BNO055_QUAT_SCALE         (1.0 / 16384.0)
#define BNO055_SYS_TRIGGER_EXTCLK 0x80U

static bno055_status_t write_reg(bno055_dev_t *dev, uint8_t reg, uint8_t val)
{
  i2c_bus_status_t st = dev->bus->mem_write(dev->bus->ctx, dev->addr7, reg,
                                            &val, 1U, dev->timeout_ms);
  return (st == I2C_BUS_OK) ? BNO055_OK : BNO055_ERR_BUS;
}

static bno055_status_t read_reg(bno055_dev_t *dev, uint8_t reg, uint8_t *val)
{
  i2c_bus_status_t st = dev->bus->mem_read(dev->bus->ctx, dev->addr7, reg,
                                           val, 1U, dev->timeout_ms);
  return (st == I2C_BUS_OK) ? BNO055_OK : BNO055_ERR_BUS;
}

static void delay_ms(bno055_dev_t *dev, uint32_t ms)
{
  if ((dev->bus != NULL) && (dev->bus->delay_ms != NULL))
  {
    dev->bus->delay_ms(dev->bus->ctx, ms);
  }
}

bno055_status_t bno055_set_mode(bno055_dev_t *dev, uint8_t mode)
{
  if ((dev == NULL) || (dev->bus == NULL) || (dev->bus->mem_write == NULL))
  {
    return BNO055_ERR_PARAM;
  }

  bno055_status_t st = write_reg(dev, BNO055_REG_OPR_MODE, mode);
  if (st != BNO055_OK)
  {
    return st;
  }
  delay_ms(dev, BNO055_MODE_SWITCH_MS);
  dev->mode = mode;
  return BNO055_OK;
}

bno055_status_t bno055_init(bno055_dev_t *dev,
                            const i2c_bus_t *bus,
                            uint8_t addr7,
                            uint8_t mode,
                            bool use_ext_xtal)
{
  if ((dev == NULL) || (bus == NULL) ||
      (bus->mem_read == NULL) || (bus->mem_write == NULL))
  {
    return BNO055_ERR_PARAM;
  }

  dev->bus = bus;
  dev->addr7 = addr7;
  dev->mode = BNO055_MODE_CONFIG;
  dev->timeout_ms = BNO055_DEFAULT_TIMEOUT_MS;
  dev->initialized = false;

  /* Ensure Page 0 */
  bno055_status_t st = write_reg(dev, BNO055_REG_PAGE_ID, 0x00U);
  if (st != BNO055_OK)
  {
    return st;
  }

  /* Verify CHIP_ID == 0xA0 */
  uint8_t chip_id = 0U;
  st = read_reg(dev, BNO055_REG_CHIP_ID, &chip_id);
  if (st != BNO055_OK)
  {
    return st;
  }
  if (chip_id != BNO055_CHIP_ID_VAL)
  {
    return BNO055_ERR_CHIP_ID;
  }

  /* Enter CONFIG mode */
  st = bno055_set_mode(dev, BNO055_MODE_CONFIG);
  if (st != BNO055_OK)
  {
    return st;
  }

  /* Normal power mode */
  st = write_reg(dev, BNO055_REG_PWR_MODE, BNO055_PWR_NORMAL);
  if (st != BNO055_OK)
  {
    return st;
  }

  /* Select external 32.768 kHz crystal if mounted (PCB_Mere_V1 & PCB_Fils) */
  uint8_t trig = use_ext_xtal ? BNO055_SYS_TRIGGER_EXTCLK : 0x00U;
  st = write_reg(dev, BNO055_REG_SYS_TRIGGER, trig);
  if (st != BNO055_OK)
  {
    return st;
  }

  /* Enter requested operating mode */
  st = bno055_set_mode(dev, mode);
  if (st != BNO055_OK)
  {
    return st;
  }

  dev->initialized = true;
  return BNO055_OK;
}

bno055_status_t bno055_read_quaternion(bno055_dev_t *dev, bno055_quat_t *q)
{
  if ((dev == NULL) || (q == NULL) || !dev->initialized)
  {
    return BNO055_ERR_PARAM;
  }

  uint8_t raw[8] = {0};
  i2c_bus_status_t st = dev->bus->mem_read(dev->bus->ctx, dev->addr7,
                                           BNO055_REG_QUA_DATA_W_L,
                                           raw, sizeof(raw), dev->timeout_ms);
  if (st != I2C_BUS_OK)
  {
    return BNO055_ERR_BUS;
  }

  int16_t rw = (int16_t)(((uint16_t)raw[1] << 8U) | (uint16_t)raw[0]);
  int16_t rx = (int16_t)(((uint16_t)raw[3] << 8U) | (uint16_t)raw[2]);
  int16_t ry = (int16_t)(((uint16_t)raw[5] << 8U) | (uint16_t)raw[4]);
  int16_t rz = (int16_t)(((uint16_t)raw[7] << 8U) | (uint16_t)raw[6]);

  double w = (double)rw * BNO055_QUAT_SCALE;
  double x = (double)rx * BNO055_QUAT_SCALE;
  double y = (double)ry * BNO055_QUAT_SCALE;
  double z = (double)rz * BNO055_QUAT_SCALE;

  double norm = sqrt((w * w) + (x * x) + (y * y) + (z * z));
  if (norm < 0.5)
  {
    return BNO055_ERR_INVALID_QUAT;
  }

  double inv_norm = 1.0 / norm;
  q->w = w * inv_norm;
  q->x = x * inv_norm;
  q->y = y * inv_norm;
  q->z = z * inv_norm;
  return BNO055_OK;
}

bno055_status_t bno055_read_calib_status(bno055_dev_t *dev, bno055_calib_t *cal)
{
  if ((dev == NULL) || (cal == NULL) || !dev->initialized)
  {
    return BNO055_ERR_PARAM;
  }

  uint8_t val = 0U;
  bno055_status_t st = read_reg(dev, BNO055_REG_CALIB_STAT, &val);
  if (st != BNO055_OK)
  {
    return st;
  }

  cal->sys = (uint8_t)((val >> 6U) & 0x03U);
  cal->gyr = (uint8_t)((val >> 4U) & 0x03U);
  cal->acc = (uint8_t)((val >> 2U) & 0x03U);
  cal->mag = (uint8_t)(val & 0x03U);
  return BNO055_OK;
}

bno055_status_t bno055_read_offsets(bno055_dev_t *dev, uint8_t out[BNO055_OFFSETS_LEN])
{
  if ((dev == NULL) || (out == NULL) || !dev->initialized)
  {
    return BNO055_ERR_PARAM;
  }

  uint8_t prev_mode = dev->mode;
  bno055_status_t st = BNO055_OK;

  if (prev_mode != BNO055_MODE_CONFIG)
  {
    st = bno055_set_mode(dev, BNO055_MODE_CONFIG);
    if (st != BNO055_OK)
    {
      return st;
    }
  }

  i2c_bus_status_t bus_st = dev->bus->mem_read(dev->bus->ctx, dev->addr7,
                                               BNO055_REG_ACC_OFFSET_XL,
                                               out, BNO055_OFFSETS_LEN,
                                               dev->timeout_ms);
  st = (bus_st == I2C_BUS_OK) ? BNO055_OK : BNO055_ERR_BUS;

  if (prev_mode != BNO055_MODE_CONFIG)
  {
    bno055_status_t rst = bno055_set_mode(dev, prev_mode);
    if (st == BNO055_OK)
    {
      st = rst;
    }
  }

  return st;
}

bno055_status_t bno055_write_offsets(bno055_dev_t *dev, const uint8_t in[BNO055_OFFSETS_LEN])
{
  if ((dev == NULL) || (in == NULL) || !dev->initialized)
  {
    return BNO055_ERR_PARAM;
  }

  uint8_t prev_mode = dev->mode;
  bno055_status_t st = BNO055_OK;

  if (prev_mode != BNO055_MODE_CONFIG)
  {
    st = bno055_set_mode(dev, BNO055_MODE_CONFIG);
    if (st != BNO055_OK)
    {
      return st;
    }
  }

  i2c_bus_status_t bus_st = dev->bus->mem_write(dev->bus->ctx, dev->addr7,
                                                BNO055_REG_ACC_OFFSET_XL,
                                                in, BNO055_OFFSETS_LEN,
                                                dev->timeout_ms);
  st = (bus_st == I2C_BUS_OK) ? BNO055_OK : BNO055_ERR_BUS;

  if (prev_mode != BNO055_MODE_CONFIG)
  {
    bno055_status_t rst = bno055_set_mode(dev, prev_mode);
    if (st == BNO055_OK)
    {
      st = rst;
    }
  }

  return st;
}

bno055_status_t bno055_read_sys_status(bno055_dev_t *dev, uint8_t *sys_status, uint8_t *sys_err)
{
  if ((dev == NULL) || (sys_status == NULL) || (sys_err == NULL) || !dev->initialized)
  {
    return BNO055_ERR_PARAM;
  }

  bno055_status_t st = read_reg(dev, BNO055_REG_SYS_STATUS, sys_status);
  if (st != BNO055_OK)
  {
    return st;
  }
  return read_reg(dev, BNO055_REG_SYS_ERR, sys_err);
}
