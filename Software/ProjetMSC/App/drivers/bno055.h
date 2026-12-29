#ifndef BNO055_H
#define BNO055_H

#include <stdbool.h>
#include <stdint.h>

#include "drivers/i2c_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BNO055_I2C_ADDR_LOW   0x28U
#define BNO055_I2C_ADDR_HIGH  0x29U /* Both PCB_Mere_V1 (I2C1) & PCB_Fils (I2C2) */
#define BNO055_CHIP_ID_VAL    0xA0U
#define BNO055_OFFSETS_LEN    22U

/* Page 0 register map (BST-BNO055-DS000-14, Table 4-2) */
#define BNO055_REG_CHIP_ID       0x00U
#define BNO055_REG_PAGE_ID       0x07U
#define BNO055_REG_QUA_DATA_W_L  0x20U
#define BNO055_REG_CALIB_STAT    0x35U
#define BNO055_REG_SYS_STATUS    0x39U
#define BNO055_REG_SYS_ERR       0x3AU
#define BNO055_REG_OPR_MODE      0x3DU
#define BNO055_REG_PWR_MODE      0x3EU
#define BNO055_REG_SYS_TRIGGER   0x3FU
#define BNO055_REG_ACC_OFFSET_XL 0x55U

/* Operation modes */
#define BNO055_MODE_CONFIG       0x00U
#define BNO055_MODE_IMUPLUS      0x08U
#define BNO055_MODE_NDOF         0x0CU

/* Power modes */
#define BNO055_PWR_NORMAL        0x00U

typedef enum {
  BNO055_OK = 0,
  BNO055_ERR_PARAM,
  BNO055_ERR_BUS,
  BNO055_ERR_CHIP_ID,
  BNO055_ERR_INVALID_QUAT
} bno055_status_t;

typedef struct {
  double w;
  double x;
  double y;
  double z;
} bno055_quat_t;

typedef struct {
  uint8_t sys;
  uint8_t gyr;
  uint8_t acc;
  uint8_t mag;
} bno055_calib_t;

typedef struct {
  const i2c_bus_t *bus;
  uint8_t  addr7;
  uint8_t  mode;
  uint32_t timeout_ms;
  bool     initialized;
} bno055_dev_t;

bno055_status_t bno055_init(bno055_dev_t *dev,
                            const i2c_bus_t *bus,
                            uint8_t addr7,
                            uint8_t mode,
                            bool use_ext_xtal);
bno055_status_t bno055_set_mode(bno055_dev_t *dev, uint8_t mode);
bno055_status_t bno055_read_quaternion(bno055_dev_t *dev, bno055_quat_t *q);
bno055_status_t bno055_read_calib_status(bno055_dev_t *dev, bno055_calib_t *cal);
bno055_status_t bno055_read_offsets(bno055_dev_t *dev, uint8_t out[BNO055_OFFSETS_LEN]);
bno055_status_t bno055_write_offsets(bno055_dev_t *dev, const uint8_t in[BNO055_OFFSETS_LEN]);
bno055_status_t bno055_read_sys_status(bno055_dev_t *dev, uint8_t *sys_status, uint8_t *sys_err);

#ifdef __cplusplus
}
#endif

#endif /* BNO055_H */
