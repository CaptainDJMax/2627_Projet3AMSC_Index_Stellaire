#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/bno055.h"
#include "drivers/gnss_nmea.h"
#include "drivers/i2c_bus.h"
#include "drivers/mcp23008.h"
#include "drivers/tmc2209.h"

static int approx_eq(double a, double b, double eps)
{
  return fabs(a - b) <= eps;
}

/* ========================================================================== */
/* TMC2209 mock and tests                                                     */
/* ========================================================================== */
typedef struct {
  uint32_t regs[128];
  uint8_t  ifcnt;
  bool     corrupt_crc;
} mock_tmc_t;

static int mock_tmc_transfer(void *ctx,
                             const uint8_t *tx, size_t tx_len,
                             uint8_t *rx, size_t rx_len,
                             uint32_t timeout_ms)
{
  (void)timeout_ms;
  mock_tmc_t *m = (mock_tmc_t *)ctx;

  if ((rx == NULL) || (rx_len == 0U))
  {
    assert(tx_len == 8U);
    assert(tx[0] == 0x05U);
    assert(tmc2209_crc8(tx, 7U) == tx[7]);
    uint8_t reg = (uint8_t)(tx[2] & 0x7FU);
    assert((tx[2] & 0x80U) != 0U);
    uint32_t val = ((uint32_t)tx[3] << 24U) |
                   ((uint32_t)tx[4] << 16U) |
                   ((uint32_t)tx[5] << 8U)  |
                   (uint32_t)tx[6];
    m->regs[reg] = val;
    m->ifcnt = (uint8_t)(m->ifcnt + 1U);
    m->regs[TMC2209_REG_IFCNT] = m->ifcnt;
    return 0;
  }

  assert(tx_len == 4U);
  assert(rx_len == 8U);
  assert(tx[0] == 0x05U);
  assert(tmc2209_crc8(tx, 3U) == tx[3]);
  uint8_t reg = (uint8_t)(tx[2] & 0x7FU);
  uint32_t val = m->regs[reg];

  rx[0] = 0x05U;
  rx[1] = 0xFFU;
  rx[2] = reg;
  rx[3] = (uint8_t)((val >> 24U) & 0xFFU);
  rx[4] = (uint8_t)((val >> 16U) & 0xFFU);
  rx[5] = (uint8_t)((val >> 8U) & 0xFFU);
  rx[6] = (uint8_t)(val & 0xFFU);
  rx[7] = tmc2209_crc8(rx, 7U);
  if (m->corrupt_crc)
  {
    rx[7] ^= 0xFFU;
  }
  return 0;
}

static void test_tmc2209(void)
{
  /* CRC8 sanity check against read datagram (0x05 0x00 0x06) and write GCONF */
  uint8_t read_ioin[3] = { 0x05U, 0x00U, 0x06U };
  assert(tmc2209_crc8(read_ioin, sizeof(read_ioin)) == 0x6FU);
  uint8_t write_gconf[7] = { 0x05U, 0x00U, 0x80U, 0x00U, 0x00U, 0x00U, 0x01U };
  assert(tmc2209_crc8(write_gconf, sizeof(write_gconf)) == 0xC0U);

  /* Microstepping mapping */
  uint8_t mres = 0xFFU;
  assert(tmc2209_microsteps_to_mres(256U, &mres) == TMC2209_OK && mres == 0U);
  assert(tmc2209_microsteps_to_mres(64U, &mres) == TMC2209_OK && mres == 2U);
  assert(tmc2209_microsteps_to_mres(8U, &mres) == TMC2209_OK && mres == 5U);
  assert(tmc2209_microsteps_to_mres(1U, &mres) == TMC2209_OK && mres == 8U);
  assert(tmc2209_microsteps_to_mres(3U, &mres) == TMC2209_ERR_PARAM);
  assert(tmc2209_mres_to_microsteps(0U) == 256U);
  assert(tmc2209_mres_to_microsteps(5U) == 8U);
  assert(tmc2209_mres_to_microsteps(9U) == 0U);

  /* Current scaling on PCB_Pere_V1 (Rsense = 120 mOhm) */
  bool vsense = false;
  uint8_t cs_low = tmc2209_ma_to_cs(500U, 120U, &vsense);
  assert(vsense == true);
  assert(cs_low >= 15U && cs_low <= 18U);

  uint8_t cs_high = tmc2209_ma_to_cs(1200U, 120U, &vsense);
  assert(vsense == false);
  assert(cs_high >= 21U && cs_high <= 24U);

  /* Actual motors: AZ 17HM15-0904S (630/220 mA), EL 16HM17-0304S (210/110 mA) */
  assert(tmc2209_ma_to_cs(630U, 120U, &vsense) == 21U && vsense == true);
  assert(tmc2209_ma_to_cs(220U, 120U, &vsense) == 7U  && vsense == true);
  assert(tmc2209_ma_to_cs(210U, 120U, &vsense) == 6U  && vsense == true);
  assert(tmc2209_ma_to_cs(110U, 120U, &vsense) == 3U  && vsense == true);

  /* Init & IFCNT verification */
  mock_tmc_t mock;
  memset(&mock, 0, sizeof(mock));
  mock.regs[TMC2209_REG_IOIN] = 0x21000001UL;
  mock.ifcnt = 254U; /* Test 8-bit wrap-around during init */
  mock.regs[TMC2209_REG_IFCNT] = mock.ifcnt;

  tmc2209_bus_t bus = { .ctx = &mock, .transfer = mock_tmc_transfer };
  tmc2209_dev_t dev;
  tmc2209_config_t cfg = {
    .bus = &bus,
    .addr = 0U,
    .rsense_mohm = TMC2209_DEFAULT_RSENSE_MOHM,
    .irun_ma = 800U,
    .ihold_ma = 250U,
    .iholddelay = 4U,
    .tpowerdown = 20U,
    .microsteps = 64U,
    .tpwmthrs = 1200U,
    .invert_dir = false,
    .intpol_256 = true
  };
  assert(tmc2209_init(&dev, &cfg) == TMC2209_OK);
  assert(dev.initialized);
  assert(mock.regs[TMC2209_REG_SLAVECONF] == (2UL << 8U));
  assert(((mock.regs[TMC2209_REG_CHOPCONF] >> 24U) & 0x0FU) == 2U); /* 1/64 */
  assert((mock.regs[TMC2209_REG_CHOPCONF] & (1UL << 28U)) != 0U);   /* intpol=1 */

  /* Change microstepping preserves intpol, TOFF, vsense */
  uint32_t chop_before = mock.regs[TMC2209_REG_CHOPCONF];
  assert(tmc2209_set_microsteps(&dev, 8U) == TMC2209_OK);
  uint32_t chop_after = mock.regs[TMC2209_REG_CHOPCONF];
  assert(((chop_after >> 24U) & 0x0FU) == 5U); /* 1/8 */
  assert((chop_after & ~(0x0FUL << 24U)) == (chop_before & ~(0x0FUL << 24U)));

  /* Diagnostic decoding */
  mock.regs[TMC2209_REG_GSTAT] = 0x02U;
  mock.regs[TMC2209_REG_DRV_STATUS] = (1UL << 31U) | (1UL << 30U) | (12UL << 16U) |
                                      (1UL << 8U) | (1UL << 2U) | (1UL << 1U) | (1UL << 0U);
  mock.regs[TMC2209_REG_SG_RESULT] = 0x0124U;
  mock.regs[TMC2209_REG_TSTEP] = 0x00012345UL;
  tmc2209_diag_t diag;
  assert(tmc2209_read_diag(&dev, &diag) == TMC2209_OK);
  assert(diag.gstat == 0x02U);
  assert(diag.stst && diag.stealth && diag.cs_actual == 12U);
  assert(diag.t120 && diag.s2ga && diag.ot && diag.otpw && !diag.olb);
  assert(diag.sg_result == 0x0124U && diag.tstep == 0x00012345UL);

  /* CRC error rejection */
  mock.corrupt_crc = true;
  uint32_t tmp = 0U;
  assert(tmc2209_read_reg(&dev, TMC2209_REG_IOIN, &tmp) == TMC2209_ERR_CRC);

  /* Elevation 16HM17-0304S init: IHOLD=110 mA (CS=3), IRUN=210 mA (CS=6), VSENSE=1 */
  mock.corrupt_crc = false;
  mock.ifcnt = 0U;
  mock.regs[TMC2209_REG_IFCNT] = 0U;
  tmc2209_config_t el_cfg = {
    .bus = &bus,
    .addr = 0U,
    .rsense_mohm = TMC2209_DEFAULT_RSENSE_MOHM,
    .irun_ma = 210U,
    .ihold_ma = 110U,
    .iholddelay = TMC2209_DEFAULT_IHOLDDELAY,
    .tpowerdown = TMC2209_DEFAULT_TPOWERDOWN,
    .microsteps = 64U,
    .tpwmthrs = 1953U,
    .invert_dir = false,
    .intpol_256 = true
  };
  assert(tmc2209_init(&dev, &el_cfg) == TMC2209_OK);
  assert((mock.regs[TMC2209_REG_CHOPCONF] & (1UL << 17U)) != 0U);      /* VSENSE=1 */
  assert((mock.regs[TMC2209_REG_IHOLD_IRUN] & 0x1FU) == 3U);           /* IHOLD CS=3 */
  assert(((mock.regs[TMC2209_REG_IHOLD_IRUN] >> 8U) & 0x1FU) == 6U);   /* IRUN CS=6 */

  /* Chopper mode toggle (SpreadCycle on/off) preserves other GCONF bits + TPWMTHRS=0 */
  uint32_t gconf_before = mock.regs[TMC2209_REG_GCONF];
  assert(tmc2209_set_spreadcycle(&dev, true) == TMC2209_OK);
  assert((mock.regs[TMC2209_REG_GCONF] & (1UL << 2U)) != 0U);
  assert((mock.regs[TMC2209_REG_GCONF] & ~(1UL << 2U)) == (gconf_before & ~(1UL << 2U)));
  assert(tmc2209_set_spreadcycle(&dev, false) == TMC2209_OK);
  assert((mock.regs[TMC2209_REG_GCONF] & (1UL << 2U)) == 0U);
  assert(mock.regs[TMC2209_REG_GCONF] == gconf_before);
  assert(tmc2209_set_tpwmthrs(&dev, 0U) == TMC2209_OK);
  assert(mock.regs[TMC2209_REG_TPWMTHRS] == 0U);

  printf("[PASS] TMC2209 tests\n");
}

/* ========================================================================== */
/* I2C mock shared by BNO055 & MCP23008                                       */
/* ========================================================================== */
typedef struct {
  uint8_t addr7;
  uint8_t reg;
  uint8_t val;
} i2c_write_log_t;

typedef struct {
  uint8_t         regs[256];
  bool            force_nack;
  i2c_write_log_t wlog[64];
  size_t          wlog_len;
  uint32_t        delay_calls;
} mock_i2c_t;

static i2c_bus_status_t mock_i2c_read(void *ctx, uint8_t addr7, uint8_t reg,
                                      uint8_t *buf, size_t len, uint32_t timeout_ms)
{
  (void)addr7;
  (void)timeout_ms;
  mock_i2c_t *m = (mock_i2c_t *)ctx;
  if (m->force_nack)
  {
    return I2C_BUS_ERR_NACK;
  }
  memcpy(buf, &m->regs[reg], len);
  return I2C_BUS_OK;
}

static i2c_bus_status_t mock_i2c_write(void *ctx, uint8_t addr7, uint8_t reg,
                                       const uint8_t *buf, size_t len, uint32_t timeout_ms)
{
  (void)timeout_ms;
  mock_i2c_t *m = (mock_i2c_t *)ctx;
  if (m->force_nack)
  {
    return I2C_BUS_ERR_NACK;
  }
  for (size_t i = 0U; i < len; i++)
  {
    m->regs[reg + i] = buf[i];
    if (m->wlog_len < 64U)
    {
      m->wlog[m->wlog_len].addr7 = addr7;
      m->wlog[m->wlog_len].reg = (uint8_t)(reg + i);
      m->wlog[m->wlog_len].val = buf[i];
      m->wlog_len++;
    }
  }
  return I2C_BUS_OK;
}

static void mock_i2c_delay(void *ctx, uint32_t ms)
{
  (void)ms;
  mock_i2c_t *m = (mock_i2c_t *)ctx;
  m->delay_calls++;
}

static void test_bno055(void)
{
  mock_i2c_t mock;
  memset(&mock, 0, sizeof(mock));
  mock.regs[BNO055_REG_CHIP_ID] = BNO055_CHIP_ID_VAL;

  i2c_bus_t bus = {
    .ctx = &mock,
    .mem_read = mock_i2c_read,
    .mem_write = mock_i2c_write,
    .delay_ms = mock_i2c_delay
  };

  bno055_dev_t dev;
  assert(bno055_init(&dev, &bus, BNO055_I2C_ADDR_HIGH, BNO055_MODE_NDOF, true) == BNO055_OK);
  assert(mock.regs[BNO055_REG_SYS_TRIGGER] == 0x80U);
  assert(mock.regs[BNO055_REG_OPR_MODE] == BNO055_MODE_NDOF);
  assert(mock.delay_calls >= 2U);

  /* Quaternion 90 deg around Z: w=cos(45)=0.7071, z=sin(45)=0.7071 */
  int16_t raw_w = 11585;
  int16_t raw_z = 11585;
  mock.regs[0x20] = (uint8_t)(raw_w & 0xFF);
  mock.regs[0x21] = (uint8_t)((raw_w >> 8) & 0xFF);
  mock.regs[0x22] = 0U;
  mock.regs[0x23] = 0U;
  mock.regs[0x24] = 0U;
  mock.regs[0x25] = 0U;
  mock.regs[0x26] = (uint8_t)(raw_z & 0xFF);
  mock.regs[0x27] = (uint8_t)((raw_z >> 8) & 0xFF);

  bno055_quat_t q;
  assert(bno055_read_quaternion(&dev, &q) == BNO055_OK);
  double norm = sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
  assert(approx_eq(norm, 1.0, 1e-12));
  assert(approx_eq(q.w, 0.70710678, 1e-4));
  assert(approx_eq(q.z, 0.70710678, 1e-4));

  /* Reject zero quaternion */
  memset(&mock.regs[0x20], 0, 8U);
  assert(bno055_read_quaternion(&dev, &q) == BNO055_ERR_INVALID_QUAT);

  /* Calibration status decode */
  mock.regs[BNO055_REG_CALIB_STAT] = (uint8_t)((3U << 6U) | (2U << 4U) | (1U << 2U) | 0U);
  bno055_calib_t cal;
  assert(bno055_read_calib_status(&dev, &cal) == BNO055_OK);
  assert(cal.sys == 3U && cal.gyr == 2U && cal.acc == 1U && cal.mag == 0U);

  /* Write & read 22 offsets and verify OPR_MODE restored */
  uint8_t offsets_in[BNO055_OFFSETS_LEN];
  uint8_t offsets_out[BNO055_OFFSETS_LEN];
  for (uint8_t i = 0U; i < BNO055_OFFSETS_LEN; i++)
  {
    offsets_in[i] = (uint8_t)(0x10U + i);
  }
  assert(bno055_write_offsets(&dev, offsets_in) == BNO055_OK);
  assert(mock.regs[BNO055_REG_OPR_MODE] == BNO055_MODE_NDOF);
  assert(bno055_read_offsets(&dev, offsets_out) == BNO055_OK);
  assert(memcmp(offsets_in, offsets_out, BNO055_OFFSETS_LEN) == 0);
  assert(mock.regs[BNO055_REG_OPR_MODE] == BNO055_MODE_NDOF);

  /* Wrong CHIP_ID rejected */
  mock.regs[BNO055_REG_CHIP_ID] = 0x55U;
  assert(bno055_init(&dev, &bus, BNO055_I2C_ADDR_HIGH, BNO055_MODE_NDOF, true) == BNO055_ERR_CHIP_ID);

  printf("[PASS] BNO055 tests\n");
}

static void test_mcp23008(void)
{
  mock_i2c_t mock;
  memset(&mock, 0, sizeof(mock));
  i2c_bus_t bus = {
    .ctx = &mock,
    .mem_read = mock_i2c_read,
    .mem_write = mock_i2c_write,
    .delay_ms = mock_i2c_delay
  };

  mcp23008_dev_t dev;
  assert(mcp23008_init(&dev, &bus, MCP23008_I2C_ADDR_DEFAULT) == MCP23008_OK);
  assert(dev.present);
  /* Verify OLAT=0x00 is strictly written BEFORE IODIR=0xFC */
  assert(mock.wlog_len >= 2U);
  assert(mock.wlog[0].reg == MCP23008_REG_OLAT && mock.wlog[0].val == 0x00U);
  assert(mock.wlog[1].reg == MCP23008_REG_IODIR && mock.wlog[1].val == 0xFCU);

  /* 4 combinations of tip power */
  assert(mcp23008_set_tip_power(&dev, true, false) == MCP23008_OK);
  assert(mock.regs[MCP23008_REG_OLAT] == 0x01U);
  assert(mcp23008_set_tip_power(&dev, false, true) == MCP23008_OK);
  assert(mock.regs[MCP23008_REG_OLAT] == 0x02U);
  assert(mcp23008_set_tip_power(&dev, true, true) == MCP23008_OK);
  assert(mock.regs[MCP23008_REG_OLAT] == 0x03U);
  assert(mcp23008_set_tip_power(&dev, false, false) == MCP23008_OK);
  assert(mock.regs[MCP23008_REG_OLAT] == 0x00U);

  /* Absent device handled gracefully */
  mock.force_nack = true;
  assert(mcp23008_init(&dev, &bus, MCP23008_I2C_ADDR_DEFAULT) == MCP23008_ERR_ABSENT);
  assert(!dev.present);

  printf("[PASS] MCP23008 tests\n");
}

/* ========================================================================== */
/* GNSS NMEA tests                                                            */
/* ========================================================================== */
static void make_nmea(const char *body, char *out, size_t out_size)
{
  uint8_t xor_sum = 0U;
  for (const char *p = body; *p != '\0'; p++)
  {
    xor_sum ^= (uint8_t)*p;
  }
  snprintf(out, out_size, "$%s*%02X\r\n", body, xor_sum);
}

static void test_gnss_nmea(void)
{
  gnss_nmea_parser_t parser;
  gnss_nmea_init(&parser);
  gnss_pvt_t pvt;
  char sentence[128];

  /* Valid Cergy/Paris RMC with leading noise */
  make_nmea("GNRMC,123519.250,A,4902.1000,N,00204.6800,E,0.12,180.5,271226,,,A",
            sentence, sizeof(sentence));
  const char *noise = "GARBAGE";
  assert(gnss_nmea_feed_buffer(&parser, (const uint8_t *)noise, strlen(noise)) == 0U);
  assert(gnss_nmea_feed_buffer(&parser, (const uint8_t *)sentence, strlen(sentence)) == 1U);

  gnss_nmea_get_pvt(&parser, &pvt);
  assert(pvt.time_valid && pvt.date_valid && pvt.pos_valid);
  assert(pvt.year == 2026U && pvt.month == 12U && pvt.day == 27U);
  assert(pvt.hour == 12U && pvt.minute == 35U && pvt.second == 19U && pvt.millisecond == 250U);
  assert(approx_eq(pvt.lat_deg, 49.035, 1e-4));
  assert(approx_eq(pvt.lon_deg, 2.078, 1e-4));

  /* Valid GGA */
  make_nmea("GNGGA,123520.000,4902.1000,N,00204.6800,E,1,09,0.9,45.2,M,46.9,M,,",
            sentence, sizeof(sentence));
  assert(gnss_nmea_feed_buffer(&parser, (const uint8_t *)sentence, strlen(sentence)) == 1U);
  gnss_nmea_get_pvt(&parser, &pvt);
  assert(pvt.fix_quality == 1U && pvt.num_sats == 9U);
  assert(pvt.alt_valid && approx_eq(pvt.alt_m, 45.2, 1e-3));
  assert(approx_eq(pvt.geoid_sep_m, 46.9, 1e-3));
  assert(approx_eq(pvt.hdop, 0.9, 1e-3));

  /* Southern / Western hemisphere */
  make_nmea("GPRMC,010203,A,3352.1300,S,07039.8000,W,0.0,0.0,010127,,,A",
            sentence, sizeof(sentence));
  assert(gnss_nmea_feed_buffer(&parser, (const uint8_t *)sentence, strlen(sentence)) == 1U);
  gnss_nmea_get_pvt(&parser, &pvt);
  assert(pvt.lat_deg < -33.86 && pvt.lon_deg < -70.66);

  /* Bad checksum rejected */
  const char *bad = "$GNRMC,123519,A,4902.1000,N,00204.6800,E,0.0,0.0,271226,,,A*00\r\n";
  uint32_t err_before = parser.checksum_errors;
  assert(gnss_nmea_feed_buffer(&parser, (const uint8_t *)bad, strlen(bad)) == 0U);
  assert(parser.checksum_errors == err_before + 1U);

  /* Void status 'V' with empty fields clears pos_valid */
  make_nmea("GNRMC,123521,V,,,,,,,271226,,,N", sentence, sizeof(sentence));
  assert(gnss_nmea_feed_buffer(&parser, (const uint8_t *)sentence, strlen(sentence)) == 1U);
  gnss_nmea_get_pvt(&parser, &pvt);
  assert(!pvt.pos_valid && pvt.time_valid && pvt.date_valid);

  printf("[PASS] GNSS NMEA tests\n");
}

int main(void)
{
  test_tmc2209();
  test_bno055();
  test_mcp23008();
  test_gnss_nmea();
  printf("ALL DRIVER TESTS PASSED\n");
  return 0;
}
