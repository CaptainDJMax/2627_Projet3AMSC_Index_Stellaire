#include "drivers/tmc2209.h"

#include <math.h>
#include <stddef.h>

/* GCONF bits */
#define GCONF_I_SCALE_ANALOG    (1UL << 0)
#define GCONF_INTERNAL_RSENSE   (1UL << 1)
#define GCONF_EN_SPREADCYCLE    (1UL << 2)
#define GCONF_SHAFT             (1UL << 3)
#define GCONF_PDN_DISABLE       (1UL << 6)
#define GCONF_MSTEP_REG_SELECT  (1UL << 7)
#define GCONF_MULTISTEP_FILT    (1UL << 8)

/* CHOPCONF fields */
#define CHOPCONF_TOFF_SHIFT     0U
#define CHOPCONF_HSTRT_SHIFT    4U
#define CHOPCONF_HEND_SHIFT     7U
#define CHOPCONF_TBL_SHIFT      15U
#define CHOPCONF_VSENSE         (1UL << 17)
#define CHOPCONF_MRES_SHIFT     24U
#define CHOPCONF_MRES_MASK      (0x0FUL << CHOPCONF_MRES_SHIFT)
#define CHOPCONF_INTPOL         (1UL << 28)

/* TMC2209 sense voltage constants (Datasheet Section 9) */
#define TMC2209_VFS_LOW_SENS_V  0.325
#define TMC2209_VFS_HIGH_SENS_V 0.180
#define TMC2209_RSENSE_INT_OHM  0.020
#define TMC2209_SQRT2           1.4142135623730951

#define TMC2209_SYNC_BYTE       0x05U
#define TMC2209_MASTER_ADDR     0xFFU

uint8_t tmc2209_crc8(const uint8_t *data, size_t len)
{
  uint8_t crc = 0U;
  for (size_t i = 0U; i < len; i++)
  {
    uint8_t cur = data[i];
    for (uint8_t j = 0U; j < 8U; j++)
    {
      if (((crc >> 7U) ^ (cur & 0x01U)) != 0U)
      {
        crc = (uint8_t)((crc << 1U) ^ 0x07U);
      }
      else
      {
        crc = (uint8_t)(crc << 1U);
      }
      cur >>= 1U;
    }
  }
  return crc;
}

tmc2209_status_t tmc2209_microsteps_to_mres(uint16_t microsteps, uint8_t *mres_out)
{
  if (mres_out == NULL)
  {
    return TMC2209_ERR_PARAM;
  }

  switch (microsteps)
  {
    case 256U: *mres_out = 0U; return TMC2209_OK;
    case 128U: *mres_out = 1U; return TMC2209_OK;
    case 64U:  *mres_out = 2U; return TMC2209_OK;
    case 32U:  *mres_out = 3U; return TMC2209_OK;
    case 16U:  *mres_out = 4U; return TMC2209_OK;
    case 8U:   *mres_out = 5U; return TMC2209_OK;
    case 4U:   *mres_out = 6U; return TMC2209_OK;
    case 2U:   *mres_out = 7U; return TMC2209_OK;
    case 1U:   *mres_out = 8U; return TMC2209_OK;
    default:   return TMC2209_ERR_PARAM;
  }
}

uint16_t tmc2209_mres_to_microsteps(uint8_t mres)
{
  if (mres > 8U)
  {
    return 0U;
  }
  return (uint16_t)(256U >> mres);
}

static uint8_t calc_cs_for_vfs(uint16_t rms_ma, double r_total_ohm, double vfs_v)
{
  double rms_a = (double)rms_ma / 1000.0;
  double cs_f = ((rms_a * 32.0 * TMC2209_SQRT2 * r_total_ohm) / vfs_v) - 1.0;
  if (cs_f < 0.0)
  {
    return 0U;
  }
  if (cs_f >= 31.0)
  {
    return 31U;
  }
  return (uint8_t)(cs_f + 0.5);
}

uint8_t tmc2209_ma_to_cs(uint16_t rms_ma, uint16_t rsense_mohm, bool *vsense_out)
{
  double r_total = ((double)rsense_mohm / 1000.0) + TMC2209_RSENSE_INT_OHM;
  double max_high_sens_ma = ((TMC2209_VFS_HIGH_SENS_V / r_total) / TMC2209_SQRT2) * 1000.0;

  bool use_vsense = ((double)rms_ma <= max_high_sens_ma);
  if (vsense_out != NULL)
  {
    *vsense_out = use_vsense;
  }

  double vfs = use_vsense ? TMC2209_VFS_HIGH_SENS_V : TMC2209_VFS_LOW_SENS_V;
  return calc_cs_for_vfs(rms_ma, r_total, vfs);
}

tmc2209_status_t tmc2209_read_reg(tmc2209_dev_t *dev, uint8_t reg, uint32_t *val)
{
  if ((dev == NULL) || (dev->bus == NULL) || (dev->bus->transfer == NULL) || (val == NULL))
  {
    return TMC2209_ERR_PARAM;
  }

  uint8_t tx[4];
  uint8_t rx[8] = {0};

  tx[0] = TMC2209_SYNC_BYTE;
  tx[1] = (uint8_t)(dev->addr & 0x03U);
  tx[2] = (uint8_t)(reg & 0x7FU);
  tx[3] = tmc2209_crc8(tx, 3U);

  if (dev->bus->transfer(dev->bus->ctx, tx, sizeof(tx), rx, sizeof(rx), dev->timeout_ms) != 0)
  {
    return TMC2209_ERR_BUS;
  }

  if ((rx[0] != TMC2209_SYNC_BYTE) ||
      (rx[1] != TMC2209_MASTER_ADDR) ||
      (rx[2] != (uint8_t)(reg & 0x7FU)))
  {
    return TMC2209_ERR_FRAME;
  }

  if (tmc2209_crc8(rx, 7U) != rx[7])
  {
    return TMC2209_ERR_CRC;
  }

  *val = ((uint32_t)rx[3] << 24U) |
         ((uint32_t)rx[4] << 16U) |
         ((uint32_t)rx[5] << 8U)  |
         (uint32_t)rx[6];
  return TMC2209_OK;
}

tmc2209_status_t tmc2209_write_reg(tmc2209_dev_t *dev, uint8_t reg, uint32_t val)
{
  if ((dev == NULL) || (dev->bus == NULL) || (dev->bus->transfer == NULL))
  {
    return TMC2209_ERR_PARAM;
  }

  uint8_t tx[8];
  tx[0] = TMC2209_SYNC_BYTE;
  tx[1] = (uint8_t)(dev->addr & 0x03U);
  tx[2] = (uint8_t)((reg & 0x7FU) | 0x80U);
  tx[3] = (uint8_t)((val >> 24U) & 0xFFU);
  tx[4] = (uint8_t)((val >> 16U) & 0xFFU);
  tx[5] = (uint8_t)((val >> 8U) & 0xFFU);
  tx[6] = (uint8_t)(val & 0xFFU);
  tx[7] = tmc2209_crc8(tx, 7U);

  if (dev->bus->transfer(dev->bus->ctx, tx, sizeof(tx), NULL, 0U, dev->timeout_ms) != 0)
  {
    return TMC2209_ERR_BUS;
  }

  return TMC2209_OK;
}

tmc2209_status_t tmc2209_write_reg_verified(tmc2209_dev_t *dev, uint8_t reg, uint32_t val)
{
  uint32_t before = 0U;
  tmc2209_status_t st = tmc2209_read_reg(dev, TMC2209_REG_IFCNT, &before);
  if (st != TMC2209_OK)
  {
    return st;
  }

  st = tmc2209_write_reg(dev, reg, val);
  if (st != TMC2209_OK)
  {
    return st;
  }

  uint32_t after = 0U;
  st = tmc2209_read_reg(dev, TMC2209_REG_IFCNT, &after);
  if (st != TMC2209_OK)
  {
    return st;
  }

  uint8_t b = (uint8_t)(before & 0xFFU);
  uint8_t a = (uint8_t)(after & 0xFFU);
  if (a != (uint8_t)(b + 1U))
  {
    return TMC2209_ERR_IFCNT;
  }

  dev->last_ifcnt = a;
  return TMC2209_OK;
}

tmc2209_status_t tmc2209_init(tmc2209_dev_t *dev, const tmc2209_config_t *cfg)
{
  if ((dev == NULL) || (cfg == NULL) || (cfg->bus == NULL) ||
      (cfg->bus->transfer == NULL) || (cfg->addr > 3U) || (cfg->rsense_mohm == 0U))
  {
    return TMC2209_ERR_PARAM;
  }

  uint8_t mres = 0U;
  tmc2209_status_t st = tmc2209_microsteps_to_mres(cfg->microsteps, &mres);
  if (st != TMC2209_OK)
  {
    return st;
  }

  dev->bus = cfg->bus;
  dev->addr = cfg->addr;
  dev->rsense_mohm = cfg->rsense_mohm;
  dev->timeout_ms = TMC2209_DEFAULT_TIMEOUT_MS;
  dev->initialized = false;

  /* 1. Verify driver presence and silicon revision */
  uint32_t ioin = 0U;
  st = tmc2209_read_reg(dev, TMC2209_REG_IOIN, &ioin);
  if (st != TMC2209_OK)
  {
    return st;
  }
  if ((uint8_t)((ioin >> 24U) & 0xFFU) != TMC2209_EXPECTED_VERSION)
  {
    return TMC2209_ERR_VERSION;
  }

  /* 1b. SLAVECONF: SENDDELAY = 2 (24 bit-times ~208 us reply turnaround) */
  st = tmc2209_write_reg_verified(dev, TMC2209_REG_SLAVECONF, (2UL << 8U));
  if (st != TMC2209_OK)
  {
    return st;
  }

  /* 2. GCONF: internal Vref, external Rsense, StealthChop, UART mode, MRES register */
  uint32_t gconf = GCONF_PDN_DISABLE | GCONF_MSTEP_REG_SELECT | GCONF_MULTISTEP_FILT;
  if (cfg->invert_dir)
  {
    gconf |= GCONF_SHAFT;
  }
  st = tmc2209_write_reg_verified(dev, TMC2209_REG_GCONF, gconf);
  if (st != TMC2209_OK)
  {
    return st;
  }
  dev->gconf_cache = gconf;

  /* 3. Compute current scaling from irun_ma (shared vsense for run & hold) */
  bool vsense = false;
  uint8_t irun_cs = tmc2209_ma_to_cs(cfg->irun_ma, cfg->rsense_mohm, &vsense);
  double r_total = ((double)cfg->rsense_mohm / 1000.0) + TMC2209_RSENSE_INT_OHM;
  double vfs = vsense ? TMC2209_VFS_HIGH_SENS_V : TMC2209_VFS_LOW_SENS_V;
  uint8_t ihold_cs = calc_cs_for_vfs(cfg->ihold_ma, r_total, vfs);
  uint8_t iholddelay = (cfg->iholddelay > 15U) ? 15U : cfg->iholddelay;

  /* 4. CHOPCONF: TOFF=3, HSTRT=5, HEND=0, TBL=2, vsense, MRES, intpol */
  uint32_t chopconf = (3UL << CHOPCONF_TOFF_SHIFT) |
                      (5UL << CHOPCONF_HSTRT_SHIFT) |
                      (0UL << CHOPCONF_HEND_SHIFT) |
                      (2UL << CHOPCONF_TBL_SHIFT) |
                      ((uint32_t)mres << CHOPCONF_MRES_SHIFT);
  if (vsense)
  {
    chopconf |= CHOPCONF_VSENSE;
  }
  if (cfg->intpol_256)
  {
    chopconf |= CHOPCONF_INTPOL;
  }
  st = tmc2209_write_reg_verified(dev, TMC2209_REG_CHOPCONF, chopconf);
  if (st != TMC2209_OK)
  {
    return st;
  }
  dev->chopconf_cache = chopconf;

  /* 5. IHOLD_IRUN */
  uint32_t ihold_irun = ((uint32_t)(ihold_cs & 0x1FU)) |
                        ((uint32_t)(irun_cs & 0x1FU) << 8U) |
                        ((uint32_t)(iholddelay & 0x0FU) << 16U);
  st = tmc2209_write_reg_verified(dev, TMC2209_REG_IHOLD_IRUN, ihold_irun);
  if (st != TMC2209_OK)
  {
    return st;
  }
  dev->ihold_irun_cache = ihold_irun;

  /* 6. TPOWERDOWN (min 2 for StealthChop AT#1) */
  uint8_t tpowerdown = (cfg->tpowerdown < 2U) ? TMC2209_DEFAULT_TPOWERDOWN : cfg->tpowerdown;
  st = tmc2209_write_reg_verified(dev, TMC2209_REG_TPOWERDOWN, (uint32_t)tpowerdown);
  if (st != TMC2209_OK)
  {
    return st;
  }

  /* 7. TPWMTHRS (StealthChop <-> SpreadCycle velocity threshold) */
  st = tmc2209_write_reg_verified(dev, TMC2209_REG_TPWMTHRS, cfg->tpwmthrs & 0x000FFFFFUL);
  if (st != TMC2209_OK)
  {
    return st;
  }

  /* 8. Clear latched GSTAT flags (write-1-to-clear) */
  st = tmc2209_write_reg_verified(dev, TMC2209_REG_GSTAT, 0x07UL);
  if (st != TMC2209_OK)
  {
    return st;
  }

  dev->initialized = true;
  return TMC2209_OK;
}

tmc2209_status_t tmc2209_set_microsteps(tmc2209_dev_t *dev, uint16_t microsteps)
{
  if ((dev == NULL) || !dev->initialized)
  {
    return TMC2209_ERR_PARAM;
  }

  uint8_t mres = 0U;
  tmc2209_status_t st = tmc2209_microsteps_to_mres(microsteps, &mres);
  if (st != TMC2209_OK)
  {
    return st;
  }

  uint32_t new_chop = (dev->chopconf_cache & ~CHOPCONF_MRES_MASK) |
                      ((uint32_t)mres << CHOPCONF_MRES_SHIFT);
  if (new_chop == dev->chopconf_cache)
  {
    return TMC2209_OK;
  }

  st = tmc2209_write_reg_verified(dev, TMC2209_REG_CHOPCONF, new_chop);
  if (st == TMC2209_OK)
  {
    dev->chopconf_cache = new_chop;
  }
  return st;
}

tmc2209_status_t tmc2209_set_current(tmc2209_dev_t *dev,
                                     uint16_t irun_ma,
                                     uint16_t ihold_ma,
                                     uint8_t iholddelay)
{
  if ((dev == NULL) || !dev->initialized)
  {
    return TMC2209_ERR_PARAM;
  }

  bool vsense = false;
  uint8_t irun_cs = tmc2209_ma_to_cs(irun_ma, dev->rsense_mohm, &vsense);
  double r_total = ((double)dev->rsense_mohm / 1000.0) + TMC2209_RSENSE_INT_OHM;
  double vfs = vsense ? TMC2209_VFS_HIGH_SENS_V : TMC2209_VFS_LOW_SENS_V;
  uint8_t ihold_cs = calc_cs_for_vfs(ihold_ma, r_total, vfs);
  uint8_t delay = (iholddelay > 15U) ? 15U : iholddelay;

  uint32_t new_chop = dev->chopconf_cache;
  if (vsense)
  {
    new_chop |= CHOPCONF_VSENSE;
  }
  else
  {
    new_chop &= ~CHOPCONF_VSENSE;
  }

  if (new_chop != dev->chopconf_cache)
  {
    tmc2209_status_t st = tmc2209_write_reg_verified(dev, TMC2209_REG_CHOPCONF, new_chop);
    if (st != TMC2209_OK)
    {
      return st;
    }
    dev->chopconf_cache = new_chop;
  }

  uint32_t ihold_irun = ((uint32_t)(ihold_cs & 0x1FU)) |
                        ((uint32_t)(irun_cs & 0x1FU) << 8U) |
                        ((uint32_t)(delay & 0x0FU) << 16U);
  tmc2209_status_t st = tmc2209_write_reg_verified(dev, TMC2209_REG_IHOLD_IRUN, ihold_irun);
  if (st == TMC2209_OK)
  {
    dev->ihold_irun_cache = ihold_irun;
  }
  return st;
}

tmc2209_status_t tmc2209_set_tpwmthrs(tmc2209_dev_t *dev, uint32_t tpwmthrs)
{
  if ((dev == NULL) || !dev->initialized)
  {
    return TMC2209_ERR_PARAM;
  }
  return tmc2209_write_reg_verified(dev, TMC2209_REG_TPWMTHRS, tpwmthrs & 0x000FFFFFUL);
}

tmc2209_status_t tmc2209_set_spreadcycle(tmc2209_dev_t *dev, bool enable)
{
  if ((dev == NULL) || !dev->initialized)
  {
    return TMC2209_ERR_PARAM;
  }

  uint32_t new_gconf = dev->gconf_cache;
  if (enable)
  {
    new_gconf |= GCONF_EN_SPREADCYCLE;
  }
  else
  {
    new_gconf &= ~GCONF_EN_SPREADCYCLE;
  }

  if (new_gconf == dev->gconf_cache)
  {
    return TMC2209_OK;
  }

  tmc2209_status_t st = tmc2209_write_reg_verified(dev, TMC2209_REG_GCONF, new_gconf);
  if (st == TMC2209_OK)
  {
    dev->gconf_cache = new_gconf;
  }
  return st;
}

tmc2209_status_t tmc2209_read_diag(tmc2209_dev_t *dev, tmc2209_diag_t *out)
{
  if ((dev == NULL) || (out == NULL))
  {
    return TMC2209_ERR_PARAM;
  }

  uint32_t gstat = 0U;
  uint32_t drv = 0U;
  uint32_t sg = 0U;
  uint32_t tstep = 0U;

  tmc2209_status_t st = tmc2209_read_reg(dev, TMC2209_REG_GSTAT, &gstat);
  if (st != TMC2209_OK)
  {
    return st;
  }
  st = tmc2209_read_reg(dev, TMC2209_REG_DRV_STATUS, &drv);
  if (st != TMC2209_OK)
  {
    return st;
  }
  st = tmc2209_read_reg(dev, TMC2209_REG_SG_RESULT, &sg);
  if (st != TMC2209_OK)
  {
    return st;
  }
  st = tmc2209_read_reg(dev, TMC2209_REG_TSTEP, &tstep);
  if (st != TMC2209_OK)
  {
    return st;
  }

  out->gstat      = (uint8_t)(gstat & 0x07U);
  out->drv_status = drv;
  out->sg_result  = (uint16_t)(sg & 0x03FFU);
  out->tstep      = tstep & 0x000FFFFFUL;

  out->otpw       = ((drv & (1UL << 0U)) != 0U);
  out->ot         = ((drv & (1UL << 1U)) != 0U);
  out->s2ga       = ((drv & (1UL << 2U)) != 0U);
  out->s2gb       = ((drv & (1UL << 3U)) != 0U);
  out->s2vsa      = ((drv & (1UL << 4U)) != 0U);
  out->s2vsb      = ((drv & (1UL << 5U)) != 0U);
  out->ola        = ((drv & (1UL << 6U)) != 0U);
  out->olb        = ((drv & (1UL << 7U)) != 0U);
  out->t120       = ((drv & (1UL << 8U)) != 0U);
  out->t143       = ((drv & (1UL << 9U)) != 0U);
  out->t150       = ((drv & (1UL << 10U)) != 0U);
  out->t157       = ((drv & (1UL << 11U)) != 0U);
  out->cs_actual  = (uint8_t)((drv >> 16U) & 0x1FU);
  out->stealth    = ((drv & (1UL << 30U)) != 0U);
  out->stst       = ((drv & (1UL << 31U)) != 0U);

  return TMC2209_OK;
}
