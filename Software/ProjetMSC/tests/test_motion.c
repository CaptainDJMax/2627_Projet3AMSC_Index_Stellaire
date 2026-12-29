#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "motion/kinematics.h"
#include "motion/mech_config.h"
#include "motion/motion_axis.h"
#include "motion/motion_pid.h"

#define PI 3.14159265358979323846

static int approx_eq(double a, double b, double eps)
{
  return fabs(a - b) <= eps;
}

static motion_quat_t quat_from_axis_angle(motion_vec3_t axis, double angle_deg)
{
  double half = (angle_deg * (PI / 180.0)) * 0.5;
  double s = sin(half);
  motion_quat_t q = { cos(half), axis.x * s, axis.y * s, axis.z * s };
  return motion_quat_normalize(q);
}

static motion_axis_cfg_t make_default_cfg(void)
{
  motion_axis_cfg_t cfg = {
    .full_steps_per_rev = 200U,
    .gear_ratio         = 10.0, /* 2000 full steps/rev -> 512000 u256/rev */
    .max_vel_deg_s      = 45.0,
    .max_accel_deg_s2   = 90.0,
    .el_limits_enabled  = false,
    .min_deg            = -90.0,
    .max_deg            = 90.0,
    .gear = {
      .fine_microsteps      = 64U,    /* weight = 4 u256 */
      .fast_microsteps      = 8U,     /* weight = 32 u256 */
      .v_up_u256_s          = 2500.0,
      .v_down_u256_s        = 1500.0,
      .v_shift_max_u256_s   = 3000.0,
      .slew_err_thresh_u256 = 20000   /* ~14 deg */
    }
  };
  return cfg;
}

typedef struct {
  double   phase;
  uint32_t upshifts;
  uint32_t downshifts;
  uint32_t pulses;
  uint32_t shift_delay_ticks;
  uint16_t pending_ms;
  double   max_freq_hz;
} sim_t;

static void sim_step(motion_axis_t *axis, sim_t *sim, double dt_s, motion_axis_cmd_t *cmd)
{
  motion_axis_step_1khz(axis, dt_s, cmd);

  if (cmd->req_microsteps != 0U)
  {
    assert(cmd->step_freq_hz == 0.0);
    if (sim->pending_ms == 0U)
    {
      sim->pending_ms = cmd->req_microsteps;
      sim->shift_delay_ticks = 2U; /* Simulate ~2 ms UART MRES write */
    }
    if (sim->shift_delay_ticks > 0U)
    {
      sim->shift_delay_ticks--;
      if (sim->shift_delay_ticks == 0U)
      {
        uint16_t prev = axis->active_microsteps;
        motion_axis_confirm_gear_shift(axis, sim->pending_ms);
        if (sim->pending_ms < prev)
        {
          sim->upshifts++;
        }
        else if (sim->pending_ms > prev)
        {
          sim->downshifts++;
        }
        sim->pending_ms = 0U;
        sim->phase = 0.0;
      }
    }
    return;
  }

  if (cmd->step_freq_hz > sim->max_freq_hz)
  {
    sim->max_freq_hz = cmd->step_freq_hz;
  }

  sim->phase += cmd->step_freq_hz * dt_s;
  while (sim->phase >= 1.0)
  {
    sim->phase -= 1.0;
    motion_axis_on_step_pulse(axis);
    sim->pulses++;
  }
}

static void test_kinematics(void)
{
  assert(approx_eq(motion_wrap_360(-10.0), 350.0, 1e-9));
  assert(approx_eq(motion_wrap_360(370.0), 10.0, 1e-9));
  assert(approx_eq(motion_wrap_360(360.0), 0.0, 1e-9));
  assert(approx_eq(motion_wrap_180(190.0), -170.0, 1e-9));
  assert(approx_eq(motion_wrap_180(-190.0), 170.0, 1e-9));
  assert(approx_eq(motion_shortest_delta_deg(355.0, 5.0), 10.0, 1e-9));
  assert(approx_eq(motion_shortest_delta_deg(5.0, 355.0), -10.0, 1e-9));

  /* ENU cardinal directions + below horizon */
  const struct { double az; double el; double x; double y; double z; } cases[] = {
    {   0.0,   0.0,  0.0,  1.0,  0.0 }, /* North */
    {  90.0,   0.0,  1.0,  0.0,  0.0 }, /* East */
    { 180.0,   0.0,  0.0, -1.0,  0.0 }, /* South */
    { 270.0,   0.0, -1.0,  0.0,  0.0 }, /* West */
    {   0.0,  90.0,  0.0,  0.0,  1.0 }, /* Zenith */
    {   0.0, -90.0,  0.0,  0.0, -1.0 }, /* Nadir */
    { 135.0, -35.0, cos(-35.0 * PI / 180.0) * sin(135.0 * PI / 180.0),
                    cos(-35.0 * PI / 180.0) * cos(135.0 * PI / 180.0),
                    sin(-35.0 * PI / 180.0) }
  };

  for (size_t i = 0U; i < (sizeof(cases) / sizeof(cases[0])); i++)
  {
    motion_vec3_t v = motion_azalt_to_vec3(cases[i].az, cases[i].el);
    assert(approx_eq(v.x, cases[i].x, 1e-9));
    assert(approx_eq(v.y, cases[i].y, 1e-9));
    assert(approx_eq(v.z, cases[i].z, 1e-9));

    double az = 0.0, el = 0.0;
    motion_vec3_to_azalt(v, &az, &el);
    assert(approx_eq(el, cases[i].el, 1e-9));
    if (fabs(cases[i].el) < 89.9)
    {
      assert(approx_eq(motion_shortest_delta_deg(az, cases[i].az), 0.0, 1e-9));
    }
  }

  /* Tilted & rotated base compensation invariance check */
  motion_vec3_t ax_tilt = { 1.0, 0.0, 0.0 };
  motion_vec3_t ax_yaw  = { 0.0, 0.0, 1.0 };
  motion_quat_t q_base = motion_quat_mul(quat_from_axis_angle(ax_yaw, 37.0),
                                         quat_from_axis_angle(ax_tilt, 18.0));
  double mech_az = 0.0, mech_el = 0.0;
  motion_sky_to_base_azalt(q_base, 125.0, 42.0, &mech_az, &mech_el);
  motion_vec3_t v_base = motion_azalt_to_vec3(mech_az, mech_el);
  motion_vec3_t v_earth_check = motion_quat_rotate_vec3(q_base, v_base);
  motion_vec3_t v_earth_ref = motion_azalt_to_vec3(125.0, 42.0);
  assert(motion_angle_between_deg(v_earth_check, v_earth_ref) < 1e-9);

  printf("[PASS] Kinematics tests\n");
}

static void test_timer_and_tpwmthrs(void)
{
  const double freqs[] = { 0.05, 0.5, 5.0, 50.0, 500.0, 5000.0, 50000.0 };
  for (size_t i = 0U; i < (sizeof(freqs) / sizeof(freqs[0])); i++)
  {
    uint16_t psc = 0U, arr = 0U;
    assert(motion_freq_to_timer_arr(freqs[i], 100000000UL, &psc, &arr));
    double actual = 100000000.0 / ((double)(psc + 1U) * (double)(arr + 1U));
    double rel_err = fabs(actual - freqs[i]) / freqs[i];
    assert(rel_err < 0.0005); /* < 0.05 % */
  }

  assert(!motion_freq_to_timer_arr(0.0, 100000000UL, &(uint16_t){0}, &(uint16_t){0}));
  assert(!motion_freq_to_timer_arr(0.01, 100000000UL, &(uint16_t){0}, &(uint16_t){0}));

  /* TPWMTHRS on PCB_Pere_V1 (TCXO 10 MHz) for AZ (100 fs/s) & EL (20 fs/s) */
  uint32_t thrs = motion_calc_tpwmthrs(MECH_AZ_TPWMTHRS_FS_S, MOTION_TMC_EXT_CLK_HZ);
  assert(thrs == 391U); /* round(10e6 / (100 * 256)) = 391 */
  assert(motion_calc_tpwmthrs(MECH_EL_TPWMTHRS_FS_S, MOTION_TMC_EXT_CLK_HZ) == 1953U);
  assert(motion_calc_tpwmthrs(0.0, MOTION_TMC_EXT_CLK_HZ) == 0U);

  printf("[PASS] Timer PSC/ARR and TPWMTHRS tests\n");
}

static void test_pid(void)
{
  motion_pid_cfg_t cfg = {
    .kp = 2.0,
    .ki = 0.5,
    .kd = 0.1,
    .deadband_deg = 0.7,
    .max_vel_deg_s = 10.0,
    .integral_limit = 5.0,
    .d_filter_alpha = 0.5
  };
  motion_pid_t pid;
  motion_pid_init(&pid, &cfg);

  /* Inside deadband: output 0, integrator frozen */
  assert(motion_pid_step(&pid, 0.5, 0.02) == 0.0);
  assert(motion_pid_step(&pid, -0.69, 0.02) == 0.0);
  assert(pid.integral == 0.0);

  /* Positive error outside deadband */
  double out = motion_pid_step(&pid, 2.0, 0.02);
  assert(out > 0.0 && out <= 10.0);

  /* Saturation & anti-windup */
  for (int i = 0; i < 200; i++)
  {
    out = motion_pid_step(&pid, 20.0, 0.05);
    assert(approx_eq(out, 10.0, 1e-9));
  }
  assert(fabs(pid.integral) <= cfg.integral_limit + 1e-9);

  motion_pid_reset(&pid);
  assert(pid.integral == 0.0 && !pid.has_prev);

  printf("[PASS] PID tests\n");
}

static void test_axis_simulations(void)
{
  const double dt = 0.001;
  motion_axis_cfg_t cfg = make_default_cfg();

  /* 1. Small 1 deg move: stays in FINE 1/64, converges cleanly */
  motion_axis_t axis;
  motion_axis_init(&axis, &cfg, 64U);
  motion_axis_set_target_deg(&axis, 1.0);
  sim_t sim = {0};
  motion_axis_cmd_t cmd = {0};
  for (int i = 0; i < 2000; i++)
  {
    sim_step(&axis, &sim, dt, &cmd);
  }
  assert(sim.upshifts == 0U && sim.downshifts == 0U);
  assert(axis.active_microsteps == 64U);
  assert(llabs(axis.target_u256 - axis.pos_u256) <= 4);
  assert(cmd.at_target);

  /* 2. Large 180 deg slew starting from unaligned FINE position */
  motion_axis_init(&axis, &cfg, 64U);
  axis.pos_u256 = 12; /* Intentionally unaligned mod 32 */
  motion_axis_set_target_deg(&axis, motion_u256_to_deg(&cfg, 12) + 180.0);
  sim = (sim_t){0};
  cmd = (motion_axis_cmd_t){0};
  for (int i = 0; i < 10000; i++)
  {
    sim_step(&axis, &sim, dt, &cmd);
    if (cmd.at_target && i > 100)
    {
      break;
    }
  }
  assert(sim.upshifts == 1U);
  assert(sim.downshifts == 1U);
  assert(axis.active_microsteps == 64U);
  assert(llabs(axis.target_u256 - axis.pos_u256) <= 4);
  assert(cmd.at_target);

  /* 3. Shortest path wrap across 360 deg: 355 -> 5 is +10 deg */
  motion_axis_init(&axis, &cfg, 64U);
  motion_axis_set_pos_deg(&axis, 355.0);
  int64_t p0 = axis.pos_u256;
  motion_axis_set_target_deg(&axis, 5.0);
  assert(axis.target_u256 > p0);
  assert(approx_eq(motion_u256_to_deg(&cfg, axis.target_u256 - p0), 10.0, 0.01));

  /* 4. Slow sidereal tracking (0.00417 deg/s) stays in FINE 1/64 */
  motion_axis_init(&axis, &cfg, 64U);
  sim = (sim_t){0};
  cmd = (motion_axis_cmd_t){0};
  for (int i = 0; i < 20000; i++)
  {
    double t = (double)i * dt;
    motion_axis_set_target_deg(&axis, 0.00417 * t);
    sim_step(&axis, &sim, dt, &cmd);
  }
  assert(sim.upshifts == 0U && axis.active_microsteps == 64U);
  double track_err_deg = fabs(motion_u256_to_deg(&cfg, axis.target_u256 - axis.pos_u256));
  assert(track_err_deg < (1.0 / 60.0)); /* sub-arcminute */

  /* 5. Velocity mode ramp & sign reversal */
  motion_axis_init(&axis, &cfg, 64U);
  motion_axis_set_velocity_deg_s(&axis, 5.0);
  sim = (sim_t){0};
  cmd = (motion_axis_cmd_t){0};
  for (int i = 0; i < 500; i++)
  {
    sim_step(&axis, &sim, dt, &cmd);
  }
  assert(axis.vel_u256_s > 0.0);
  int64_t pos_mid = axis.pos_u256;
  motion_axis_set_velocity_deg_s(&axis, -5.0);
  for (int i = 0; i < 500; i++)
  {
    sim_step(&axis, &sim, dt, &cmd);
  }
  assert(axis.vel_u256_s < 0.0);
  assert(axis.pos_u256 < pos_mid);

  /* 6. Actual 0.9 deg motors (400 full steps/rev) + GT2 20/60 belt ratio (3.0:1) */
  assert(MECH_DEFAULT_INPUT_TEETH == 20U);
  assert(MECH_DEFAULT_OUTPUT_TEETH == 60U);
  assert(approx_eq(MECH_DEFAULT_GEAR_RATIO, 3.0, 1e-12));
  assert(MECH_AZ_FULL_STEPS_PER_REV == 400U);
  assert(MECH_EL_FULL_STEPS_PER_REV == 400U);

  motion_axis_cfg_t gt2_cfg = {
    .full_steps_per_rev = MECH_EL_FULL_STEPS_PER_REV,
    .gear_ratio         = MECH_DEFAULT_GEAR_RATIO,
    .max_vel_deg_s      = MECH_EL_MAX_VEL_DEG_S,
    .max_accel_deg_s2   = MECH_EL_MAX_ACCEL_DEG_S2,
    .el_limits_enabled  = false,
    .min_deg            = -90.0,
    .max_deg            = 90.0,
    .gear = {
      .fine_microsteps      = 64U,
      .fast_microsteps      = 8U,
      .v_up_u256_s          = 2500.0,
      .v_down_u256_s        = 1500.0,
      .v_shift_max_u256_s   = 3000.0,
      .slew_err_thresh_u256 = 12800
    }
  };
  motion_axis_init(&axis, &gt2_cfg, 64U);
  /* 400 full steps * 3.0 * 256 u256 = 307200 u256/rev */
  assert(motion_deg_to_u256(&gt2_cfg, 360.0) == 307200);
  /* 1 microstep in 1/64 (4 u256) = 0.0046875 deg = 0.28125 arcmin */
  assert(approx_eq(motion_u256_to_deg(&gt2_cfg, 4) * 60.0, 0.28125, 1e-6));

  /* Real EL 90 deg slew: 400 steps/rev, 3.0:1, 20 deg/s, 40 deg/s^2 */
  motion_axis_set_target_deg(&axis, 90.0);
  sim = (sim_t){0};
  cmd = (motion_axis_cmd_t){0};
  for (int i = 0; i < 10000; i++)
  {
    sim_step(&axis, &sim, dt, &cmd);
    if (cmd.at_target && i > 100)
    {
      break;
    }
  }
  assert(sim.upshifts == 1U);
  assert(sim.downshifts == 1U);
  assert(axis.active_microsteps == 64U);
  assert(llabs(axis.target_u256 - axis.pos_u256) <= 4);
  assert(cmd.at_target);

  motion_axis_set_pos_deg(&axis, 10.0);
  int64_t saved_pos = axis.pos_u256;
  /* Change gear ratio to 20/40 = 2.0 while idle: no jump in pos_u256 or target */
  motion_axis_set_gear_ratio(&axis, 40.0 / 20.0);
  assert(approx_eq(axis.cfg.gear_ratio, 2.0, 1e-12));
  assert(axis.pos_u256 == saved_pos);
  assert(axis.target_u256 == saved_pos);
  assert(motion_deg_to_u256(&axis.cfg, 360.0) == 204800);

  printf("[PASS] Axis 1kHz simulation & 0.9deg GT2 20/60 gear tests\n");
}

static void test_360_elevation_reachability(void)
{
  motion_quat_t q_id = { 1.0, 0.0, 0.0, 0.0 };
  double az = 0.0, el = 0.0;

  motion_sky_to_base_azalt(q_id, 0.0, 135.0, &az, &el);
  if (!approx_eq(motion_shortest_delta_deg(az, 0.0), 0.0, 1e-6) ||
      !approx_eq(motion_shortest_delta_deg(el, 135.0), 0.0, 1e-6))
  {
    fprintf(stderr, "[RED] el=135 folded to az=%.2f el=%.2f (expected az=0.00 el=135.00)\n", az, el);
    assert(0);
  }

  motion_sky_to_base_azalt(q_id, 0.0, 180.0, &az, &el);
  assert(approx_eq(motion_shortest_delta_deg(az, 0.0), 0.0, 1e-6));
  assert(approx_eq(motion_shortest_delta_deg(el, 180.0), 0.0, 1e-6));

  motion_sky_to_base_azalt(q_id, 0.0, 270.0, &az, &el);
  assert(approx_eq(motion_shortest_delta_deg(az, 0.0), 0.0, 1e-6));
  assert(approx_eq(motion_shortest_delta_deg(el, 270.0), 0.0, 1e-6));

  motion_sky_to_base_azalt(q_id, 45.0, 90.0, &az, &el);
  assert(approx_eq(motion_shortest_delta_deg(az, 45.0), 0.0, 1e-6));
  assert(approx_eq(motion_shortest_delta_deg(el, 90.0), 0.0, 1e-6));

  /* Tilted base with flipped elevation hemisphere (135 deg) */
  motion_vec3_t ax_tilt = { 1.0, 0.0, 0.0 };
  motion_quat_t q_base = quat_from_axis_angle(ax_tilt, 15.0);
  motion_sky_to_base_azalt(q_base, 40.0, 135.0, &az, &el);
  assert(el > 90.0 && el < 270.0);
  motion_vec3_t v_base = motion_azalt_to_vec3(az, el);
  motion_vec3_t v_earth_check = motion_quat_rotate_vec3(q_base, v_base);
  motion_vec3_t v_earth_ref = motion_azalt_to_vec3(40.0, 135.0);
  assert(motion_angle_between_deg(v_earth_check, v_earth_ref) < 1e-9);

  printf("[PASS] 360-degree elevation reachability tests\n");
}

static void test_shadow_timer_ramp_smoothness(void)
{
  const uint32_t clk_hz = 100000000UL;
  const uint64_t ticks_per_ms = clk_hz / 1000UL;
  const double dt = 0.001;

  motion_axis_cfg_t az_cfg = {
    .full_steps_per_rev = MECH_AZ_FULL_STEPS_PER_REV,
    .gear_ratio         = MECH_DEFAULT_GEAR_RATIO,
    .max_vel_deg_s      = MECH_AZ_MAX_VEL_DEG_S,
    .max_accel_deg_s2   = MECH_AZ_MAX_ACCEL_DEG_S2,
    .el_limits_enabled  = false,
    .min_deg            = -90.0,
    .max_deg            = 90.0,
    .gear = {
      .fine_microsteps      = 64U,
      .fast_microsteps      = 8U,
      .v_up_u256_s          = 2500.0,
      .v_down_u256_s        = 1500.0,
      .v_shift_max_u256_s   = 3000.0,
      .slew_err_thresh_u256 = 12800
    }
  };

  motion_axis_t axis;
  motion_axis_init(&axis, &az_cfg, 64U);
  motion_axis_set_target_deg(&axis, 90.0);

  bool running = false;
  uint16_t cur_psc = 0U, cur_arr = 0U, cur_ccr = 0U;
  uint16_t next_psc = 0U, next_arr = 0U, next_ccr = 0U;
  uint64_t cnt_clk = 0U;
  uint64_t now_clk = 0U;
  uint64_t last_pulse_clk = 0U;
  bool has_last_pulse = false;
  double prev_freq_hz = 0.0;
  bool has_prev_freq = false;
  double max_freq_jump_hz = 0.0;
  bool arrived = false;

  for (int ms = 0; ms < 4000; ms++)
  {
    motion_axis_cmd_t cmd = {0};
    motion_axis_step_1khz(&axis, dt, &cmd);

    if (cmd.req_microsteps != 0U)
    {
      running = false;
      has_last_pulse = false;
      has_prev_freq = false;
      motion_axis_confirm_gear_shift(&axis, cmd.req_microsteps);
    }
    else if ((cmd.dir == 0) || (cmd.step_freq_hz <= 0.0))
    {
      running = false;
      has_last_pulse = false;
      has_prev_freq = false;
    }
    else
    {
      uint16_t psc = 0U, arr = 0U;
      assert(motion_freq_to_timer_arr(cmd.step_freq_hz, clk_hz, &psc, &arr));
      uint32_t pulse_ticks = (5U * (clk_hz / 1000000UL)) / ((uint32_t)psc + 1U);
      uint32_t max_ccr = ((uint32_t)arr + 1U) / 2U;
      if (max_ccr == 0U) { max_ccr = 1U; }
      if (pulse_ticks == 0U) { pulse_ticks = 1U; }
      if (pulse_ticks > max_ccr) { pulse_ticks = max_ccr; }
      uint16_t ccr = (uint16_t)pulse_ticks;

      next_psc = psc;
      next_arr = arr;
      next_ccr = ccr;
      if (!running)
      {
        cur_psc = psc;
        cur_arr = arr;
        cur_ccr = ccr;
        cnt_clk = 0U;
        running = true;
        /* Rising edge #1 occurs immediately at CNT=0 in PWM1 mode */
        last_pulse_clk = now_clk;
        has_last_pulse = true;
        prev_freq_hz = 0.0;
        has_prev_freq = true;
      }
      else
      {
        uint32_t cnt_reg = (uint32_t)(cnt_clk / (uint64_t)(cur_psc + 1U));
        if (motion_timer_should_retrigger(cnt_reg, cur_psc, cur_arr, cur_ccr,
                                          psc, arr, false))
        {
          /* Simulate EGR.UG with URS=0: counts previous pulse & starts next edge */
          cur_psc = psc;
          cur_arr = arr;
          cur_ccr = ccr;
          cnt_clk = 0U;
          motion_axis_on_step_pulse(&axis);
          if (has_last_pulse)
          {
            double inst_freq = (double)clk_hz / (double)(now_clk - last_pulse_clk);
            if (has_prev_freq)
            {
              double jump = fabs(inst_freq - prev_freq_hz);
              if (jump > max_freq_jump_hz)
              {
                max_freq_jump_hz = jump;
              }
            }
            prev_freq_hz = inst_freq;
            has_prev_freq = true;
          }
          last_pulse_clk = now_clk;
          has_last_pulse = true;
        }
      }
    }

    /* Advance hardware timer by 1 ms */
    uint64_t rem = ticks_per_ms;
    while (running && (rem > 0U))
    {
      uint64_t period_clk = (uint64_t)(cur_psc + 1U) * (uint64_t)(cur_arr + 1U);
      uint64_t to_uev = (cnt_clk < period_clk) ? (period_clk - cnt_clk) : 1U;
      if (to_uev <= rem)
      {
        now_clk += to_uev;
        rem -= to_uev;
        cnt_clk = 0U;
        cur_psc = next_psc;
        cur_arr = next_arr;
        cur_ccr = next_ccr;
        motion_axis_on_step_pulse(&axis);

        if (has_last_pulse)
        {
          double inst_freq = (double)clk_hz / (double)(now_clk - last_pulse_clk);
          if (has_prev_freq)
          {
            double jump = fabs(inst_freq - prev_freq_hz);
            if (jump > max_freq_jump_hz)
            {
              max_freq_jump_hz = jump;
            }
          }
          prev_freq_hz = inst_freq;
          has_prev_freq = true;
        }
        last_pulse_clk = now_clk;
        has_last_pulse = true;
      }
      else
      {
        cnt_clk += rem;
        now_clk += rem;
        rem = 0U;
      }
    }
    now_clk += rem;
    if (cmd.at_target && (ms > 100))
    {
      arrived = true;
      break;
    }
  }

  if (max_freq_jump_hz >= 120.0)
  {
    fprintf(stderr, "[RED] shadow timer jumped %.2f Hz between consecutive pulses (limit 120.0 Hz)\n",
            max_freq_jump_hz);
    assert(0);
  }
  assert(arrived);
  assert(approx_eq(motion_axis_get_pos_deg(&axis), 90.0, 0.01));

  printf("[PASS] Shadow timer ramp smoothness test (max jump %.2f Hz)\n", max_freq_jump_hz);
}

static void test_silent_gear_and_rel_move(void)
{
  const double dt = 0.001;
  motion_axis_cfg_t az_cfg = {
    .full_steps_per_rev = MECH_AZ_FULL_STEPS_PER_REV,
    .gear_ratio         = MECH_DEFAULT_GEAR_RATIO,
    .max_vel_deg_s      = MECH_AZ_MAX_VEL_DEG_S,
    .max_accel_deg_s2   = MECH_AZ_MAX_ACCEL_DEG_S2,
    .el_limits_enabled  = false,
    .min_deg            = -90.0,
    .max_deg            = 90.0,
    .gear = {
      .fine_microsteps      = 64U,
      .fast_microsteps      = 8U,
      .v_up_u256_s          = 2500.0,
      .v_down_u256_s        = 1500.0,
      .v_shift_max_u256_s   = 3000.0,
      .slew_err_thresh_u256 = 12800
    }
  };

  /* 1. adaptive_gear = false (silent mode): 90 deg slew stays locked in 1/64 */
  motion_axis_t axis;
  motion_axis_init(&axis, &az_cfg, 64U);
  motion_axis_set_adaptive_gear(&axis, false);
  motion_axis_set_target_deg(&axis, 90.0);
  sim_t sim = {0};
  motion_axis_cmd_t cmd = {0};
  for (int i = 0; i < 6000; i++)
  {
    sim_step(&axis, &sim, dt, &cmd);
    if (cmd.at_target && (i > 100))
    {
      break;
    }
  }
  assert(sim.upshifts == 0U && sim.downshifts == 0U);
  assert(axis.active_microsteps == 64U);
  assert(cmd.at_target);
  assert(approx_eq(motion_axis_get_pos_deg(&axis), 90.0, 0.01));

  /* 2. cancel_gear_shift unblocks axis without modifying active_microsteps */
  motion_axis_init(&axis, &az_cfg, 64U);
  motion_axis_set_target_deg(&axis, 90.0);
  motion_axis_step_1khz(&axis, dt, &cmd);
  assert(cmd.req_microsteps == 8U);
  assert(axis.shift_in_progress);
  motion_axis_cancel_gear_shift(&axis);
  assert(!axis.shift_in_progress);
  assert(!axis.gear_shift_enabled);
  assert(axis.active_microsteps == 64U);
  motion_axis_step_1khz(&axis, dt, &cmd);
  assert(cmd.req_microsteps == 0U && cmd.dir > 0);

  /* 3. Relative move of +360 deg traverses exactly 307200 u256 (1 full rev) */
  motion_axis_init(&axis, &az_cfg, 64U);
  motion_axis_set_target_rel_deg(&axis, 360.0);
  assert(axis.target_u256 == 307200);
  sim = (sim_t){0};
  cmd = (motion_axis_cmd_t){0};
  for (int i = 0; i < 15000; i++)
  {
    sim_step(&axis, &sim, dt, &cmd);
    if (cmd.at_target && (i > 100))
    {
      break;
    }
  }
  assert(cmd.at_target);
  assert(llabs(axis.pos_u256 - 307200) <= 4);

  /* 4. motion_timer_should_retrigger guards active pulse and pending UIF */
  assert(!motion_timer_should_retrigger(10U, 0U, 10000U, 500U, 0U, 5000U, false));
  assert(!motion_timer_should_retrigger(6000U, 0U, 10000U, 500U, 0U, 5000U, true));
  assert(!motion_timer_should_retrigger(6000U, 0U, 10000U, 500U, 0U, 12000U, false));
  assert(motion_timer_should_retrigger(6000U, 0U, 10000U, 500U, 0U, 5000U, false));

  printf("[PASS] Silent mode, cancel_gear_shift & relative 360-deg move tests\n");
}

int main(void)
{
  test_kinematics();
  test_timer_and_tpwmthrs();
  test_pid();
  test_axis_simulations();
  test_360_elevation_reachability();
  test_shadow_timer_ramp_smoothness();
  test_silent_gear_and_rel_move();
  printf("ALL MOTION TESTS PASSED\n");
  return 0;
}
