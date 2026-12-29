#ifndef MECH_CONFIG_H
#define MECH_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MOTION_U256_PER_FULL_STEP 256.0
#define MOTION_TMC_EXT_CLK_HZ     10000000UL /* TCXO 10 MHz on PCB_Pere_V1 */

/* Nominal GT2 2mm belt transmission (to be verified/adjusted on bench via CLI) */
#define MECH_DEFAULT_INPUT_TEETH  20U
#define MECH_DEFAULT_OUTPUT_TEETH 60U
#define MECH_DEFAULT_GEAR_RATIO   ((double)MECH_DEFAULT_OUTPUT_TEETH / (double)MECH_DEFAULT_INPUT_TEETH)

/* Azimuth motor: StepperOnline 17HM15-0904S (NEMA 17, 0.9 deg, 0.9 A/phase, 5.3 Ohm, 13 mH) */
#define MECH_AZ_FULL_STEPS_PER_REV 400U
#define MECH_AZ_IRUN_MA            630U  /* vsense=1, CS=21 (~625 mA RMS / ~884 mA peak on 120 mOhm) */
#define MECH_AZ_IHOLD_MA           220U  /* vsense=1, CS=7  (~227 mA RMS on 120 mOhm) */
#define MECH_AZ_MAX_VEL_DEG_S      45.0  /* 150 full steps/s at 3.0:1 */
#define MECH_AZ_MAX_ACCEL_DEG_S2   90.0
#define MECH_AZ_TPWMTHRS_FS_S      100.0 /* StealthChop -> SpreadCycle at 30 deg/s (TPWMTHRS=391) */

/* Elevation motor: StepperOnline 16HM17-0304S (NEMA 16, 0.9 deg, 0.3 A/phase, 40 Ohm, 110 mH, 12 V) */
#define MECH_EL_FULL_STEPS_PER_REV 400U
#define MECH_EL_IRUN_MA            210U  /* vsense=1, CS=6  (~199 mA RMS / ~281 mA peak on 120 mOhm) */
#define MECH_EL_IHOLD_MA           110U  /* vsense=1, CS=3  (~114 mA RMS on 120 mOhm, holds arm gravity) */
#define MECH_EL_MAX_VEL_DEG_S      20.0  /* Limited by 110 mH inductance (66.7 full steps/s at 3.0:1) */
#define MECH_EL_MAX_ACCEL_DEG_S2   40.0
#define MECH_EL_TPWMTHRS_FS_S      20.0  /* Early SpreadCycle switch at 6 deg/s (TPWMTHRS=1953) */

typedef enum {
  MOTION_AXIS_AZ = 0,
  MOTION_AXIS_EL = 1,
  MOTION_AXIS_COUNT = 2
} motion_axis_id_t;

typedef struct {
  uint16_t fine_microsteps;      /* e.g. 64 (slow precise tracking) */
  uint16_t fast_microsteps;      /* e.g. 8 (fast slew / rapid tracking) */
  double   v_up_u256_s;          /* Velocity threshold to upshift FINE -> FAST */
  double   v_down_u256_s;        /* Velocity threshold to downshift FAST -> FINE (< v_up) */
  double   v_shift_max_u256_s;   /* Max speed allowed when issuing UART MRES shift */
  int64_t  slew_err_thresh_u256; /* Position error threshold to request FAST gear */
} motion_gear_cfg_t;

typedef struct {
  uint32_t          full_steps_per_rev; /* Motor full steps per revolution (0.9 deg = 400) */
  double            gear_ratio;         /* Output reduction ratio (motor rev / axis rev) */
  double            max_vel_deg_s;      /* Maximum axis angular velocity (deg/s) */
  double            max_accel_deg_s2;   /* Maximum axis angular acceleration (deg/s^2) */
  bool              el_limits_enabled;  /* Disabled by default (double slip ring) */
  double            min_deg;            /* Used only if el_limits_enabled == true */
  double            max_deg;            /* Used only if el_limits_enabled == true */
  motion_gear_cfg_t gear;
} motion_axis_cfg_t;

static inline double motion_u256_per_deg(const motion_axis_cfg_t *cfg)
{
  return ((double)cfg->full_steps_per_rev * cfg->gear_ratio * MOTION_U256_PER_FULL_STEP) / 360.0;
}

static inline int64_t motion_deg_to_u256(const motion_axis_cfg_t *cfg, double deg)
{
  double val = deg * motion_u256_per_deg(cfg);
  return (val >= 0.0) ? (int64_t)(val + 0.5) : (int64_t)(val - 0.5);
}

static inline double motion_u256_to_deg(const motion_axis_cfg_t *cfg, int64_t pos_u256)
{
  return (double)pos_u256 / motion_u256_per_deg(cfg);
}

#ifdef __cplusplus
}
#endif

#endif /* MECH_CONFIG_H */
