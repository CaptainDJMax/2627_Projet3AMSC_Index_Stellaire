#ifndef MOTION_AXIS_H
#define MOTION_AXIS_H

#include <stdbool.h>
#include <stdint.h>

#include "motion/mech_config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  MOTION_MODE_IDLE = 0,
  MOTION_MODE_POSITION,
  MOTION_MODE_VELOCITY
} motion_mode_t;

typedef struct {
  int8_t   dir;            /* -1, 0, +1 */
  double   step_freq_hz;   /* STEP pulse frequency (0 = stopped) */
  uint16_t req_microsteps; /* Non-zero when MotionTask must shift TMC2209 MRES */
  bool     at_target;      /* True when POSITION mode settled at target */
} motion_axis_cmd_t;

typedef struct {
  motion_axis_cfg_t cfg;
  motion_mode_t     mode;
  volatile int64_t  pos_u256;
  int64_t           target_u256;
  double            vel_u256_s;
  double            vel_cmd_u256_s;
  volatile int8_t   active_dir;
  volatile uint16_t active_microsteps;
  uint16_t          pending_microsteps;
  bool              shift_in_progress;
  bool              gear_shift_enabled;
} motion_axis_t;

void motion_axis_init(motion_axis_t *axis,
                      const motion_axis_cfg_t *cfg,
                      uint16_t initial_microsteps);
void motion_axis_set_pos_deg(motion_axis_t *axis, double deg);
double motion_axis_get_pos_deg(const motion_axis_t *axis);
void motion_axis_set_gear_ratio(motion_axis_t *axis, double gear_ratio);
void motion_axis_set_adaptive_gear(motion_axis_t *axis, bool enable);
void motion_axis_set_target_deg(motion_axis_t *axis, double target_deg);
void motion_axis_set_target_rel_deg(motion_axis_t *axis, double delta_deg);
void motion_axis_set_velocity_deg_s(motion_axis_t *axis, double vel_deg_s);
void motion_axis_stop(motion_axis_t *axis);

/**
 * @brief Called from TIM1/TIM8 update ISR on every generated STEP pulse.
 */
void motion_axis_on_step_pulse(motion_axis_t *axis);

/**
 * @brief 1 kHz motion planner update. Computes direction, STEP frequency, and
 *        adaptive microstep gear-shift requests (zero lost steps).
 */
void motion_axis_step_1khz(motion_axis_t *axis, double dt_s, motion_axis_cmd_t *out);

/**
 * @brief Confirm that MotionTask successfully updated TMC2209 MRES via UART.
 */
void motion_axis_confirm_gear_shift(motion_axis_t *axis, uint16_t applied_microsteps);

/**
 * @brief Cancel a pending gear shift after UART failure without changing
 *        active_microsteps, and disable adaptive gear shifting until re-enabled.
 */
void motion_axis_cancel_gear_shift(motion_axis_t *axis);

/**
 * @brief Decide whether to force a shadow-buffered timer Update Event (EGR.UG)
 *        so an accelerating STEP ramp does not stall on a long initial period.
 */
bool motion_timer_should_retrigger(uint32_t cnt,
                                   uint16_t cur_psc,
                                   uint16_t cur_arr,
                                   uint16_t cur_ccr,
                                   uint16_t new_psc,
                                   uint16_t new_arr,
                                   bool uif_pending);

/**
 * @brief Compute 16-bit (PSC, ARR) pair for target STEP frequency on a timer.
 */
bool motion_freq_to_timer_arr(double freq_hz,
                              uint32_t tim_clk_hz,
                              uint16_t *psc_out,
                              uint16_t *arr_out);

/**
 * @brief Compute TMC2209 TPWMTHRS register value for StealthChop <-> SpreadCycle
 *        switching velocity (default external TCXO on PCB_Pere_V1 = 10 MHz).
 */
uint32_t motion_calc_tpwmthrs(double switch_fullsteps_per_sec, uint32_t f_clk_hz);

#ifdef __cplusplus
}
#endif

#endif /* MOTION_AXIS_H */
