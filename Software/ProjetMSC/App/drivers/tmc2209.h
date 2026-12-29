#ifndef TMC2209_H
#define TMC2209_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Register addresses (TMC2209 Datasheet Rev. 1.03, Section 5) */
#define TMC2209_REG_GCONF       0x00U
#define TMC2209_REG_GSTAT       0x01U
#define TMC2209_REG_IFCNT       0x02U
#define TMC2209_REG_SLAVECONF   0x03U
#define TMC2209_REG_IOIN        0x06U
#define TMC2209_REG_IHOLD_IRUN  0x10U
#define TMC2209_REG_TPOWERDOWN  0x11U
#define TMC2209_REG_TSTEP       0x12U
#define TMC2209_REG_TPWMTHRS    0x13U
#define TMC2209_REG_TCOOLTHRS   0x14U
#define TMC2209_REG_SGTHRS      0x40U
#define TMC2209_REG_SG_RESULT   0x41U
#define TMC2209_REG_MSCNT       0x6AU
#define TMC2209_REG_CHOPCONF    0x6CU
#define TMC2209_REG_DRV_STATUS  0x6FU
#define TMC2209_REG_PWMCONF     0x70U

#define TMC2209_EXPECTED_VERSION 0x21U

/* Default hardware parameters on PCB_Pere_V1 */
#define TMC2209_DEFAULT_RSENSE_MOHM 120U
#define TMC2209_DEFAULT_TPOWERDOWN  20U
#define TMC2209_DEFAULT_IHOLDDELAY  4U
#define TMC2209_DEFAULT_TIMEOUT_MS  50U

typedef enum {
  TMC2209_OK = 0,
  TMC2209_ERR_PARAM,
  TMC2209_ERR_BUS,
  TMC2209_ERR_FRAME,
  TMC2209_ERR_CRC,
  TMC2209_ERR_VERSION,
  TMC2209_ERR_IFCNT
} tmc2209_status_t;

/**
 * @brief Single-wire UART transport interface for TMC2209.
 *        When rx_len == 0: write-only transaction (tx_len bytes).
 *        When rx_len > 0: transmit tx (tx_len bytes) with RX muted (echo ignore),
 *        then receive rx (rx_len bytes) from the driver.
 */
typedef struct {
  void *ctx;
  int (*transfer)(void *ctx,
                  const uint8_t *tx, size_t tx_len,
                  uint8_t *rx, size_t rx_len,
                  uint32_t timeout_ms);
} tmc2209_bus_t;

typedef struct {
  const tmc2209_bus_t *bus;
  uint8_t  addr;         /* 0..3 (MS1/MS2) */
  uint16_t rsense_mohm;  /* External sense resistor in mOhm (120 on PCB_Pere_V1) */
  uint16_t irun_ma;      /* Run RMS current in mA */
  uint16_t ihold_ma;     /* Standstill RMS current in mA */
  uint8_t  iholddelay;   /* 0..15 */
  uint8_t  tpowerdown;   /* 2..255 (min 2 for StealthChop autotuning) */
  uint16_t microsteps;   /* 1, 2, 4, 8, 16, 32, 64, 128, 256 */
  uint32_t tpwmthrs;     /* 0..0xFFFFF (0 disables SpreadCycle switch) */
  bool     invert_dir;   /* GCONF.shaft */
  bool     intpol_256;   /* CHOPCONF.intpol (recommended: true) */
} tmc2209_config_t;

typedef struct {
  uint8_t  gstat;
  uint32_t drv_status;
  uint16_t sg_result;
  uint32_t tstep;
  uint8_t  cs_actual;
  bool     otpw;
  bool     ot;
  bool     s2ga;
  bool     s2gb;
  bool     s2vsa;
  bool     s2vsb;
  bool     ola;
  bool     olb;
  bool     t120;
  bool     t143;
  bool     t150;
  bool     t157;
  bool     stealth;
  bool     stst;
} tmc2209_diag_t;

typedef struct {
  const tmc2209_bus_t *bus;
  uint8_t  addr;
  uint16_t rsense_mohm;
  uint32_t timeout_ms;
  uint32_t gconf_cache;
  uint32_t chopconf_cache;
  uint32_t ihold_irun_cache;
  uint8_t  last_ifcnt;
  bool     initialized;
} tmc2209_dev_t;

uint8_t tmc2209_crc8(const uint8_t *data, size_t len);
tmc2209_status_t tmc2209_microsteps_to_mres(uint16_t microsteps, uint8_t *mres_out);
uint16_t tmc2209_mres_to_microsteps(uint8_t mres);
uint8_t tmc2209_ma_to_cs(uint16_t rms_ma, uint16_t rsense_mohm, bool *vsense_out);

tmc2209_status_t tmc2209_read_reg(tmc2209_dev_t *dev, uint8_t reg, uint32_t *val);
tmc2209_status_t tmc2209_write_reg(tmc2209_dev_t *dev, uint8_t reg, uint32_t val);
tmc2209_status_t tmc2209_write_reg_verified(tmc2209_dev_t *dev, uint8_t reg, uint32_t val);

tmc2209_status_t tmc2209_init(tmc2209_dev_t *dev, const tmc2209_config_t *cfg);
tmc2209_status_t tmc2209_set_microsteps(tmc2209_dev_t *dev, uint16_t microsteps);
tmc2209_status_t tmc2209_set_current(tmc2209_dev_t *dev,
                                     uint16_t irun_ma,
                                     uint16_t ihold_ma,
                                     uint8_t iholddelay);
tmc2209_status_t tmc2209_set_tpwmthrs(tmc2209_dev_t *dev, uint32_t tpwmthrs);
tmc2209_status_t tmc2209_set_spreadcycle(tmc2209_dev_t *dev, bool enable);
tmc2209_status_t tmc2209_read_diag(tmc2209_dev_t *dev, tmc2209_diag_t *out);

#ifdef __cplusplus
}
#endif

#endif /* TMC2209_H */
