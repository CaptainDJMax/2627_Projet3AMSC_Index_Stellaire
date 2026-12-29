#include "motion/motion_axis.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>

#include "motion/kinematics.h"

static double clamp_d(double v, double lo, double hi)
{
  if (v < lo)
  {
    return lo;
  }
  if (v > hi)
  {
    return hi;
  }
  return v;
}

static int64_t step_weight_u256(uint16_t microsteps)
{
  if (microsteps == 0U)
  {
    return 1;
  }
  return (int64_t)(256U / microsteps);
}

static double move_towards(double current, double target, double max_delta)
{
  double diff = target - current;
  if (fabs(diff) <= max_delta)
  {
    return target;
  }
  return current + ((diff > 0.0) ? max_delta : -max_delta);
}

static void zero_cmd(motion_axis_cmd_t *out, bool at_target)
{
  out->dir = 0;
  out->step_freq_hz = 0.0;
  out->req_microsteps = 0U;
  out->at_target = at_target;
}

static void request_gear_shift(motion_axis_t *axis, uint16_t target_ms, motion_axis_cmd_t *out)
{
  axis->shift_in_progress = true;
  axis->pending_microsteps = target_ms;
  axis->vel_u256_s = 0.0;
  axis->active_dir = 0;
  out->dir = 0;
  out->step_freq_hz = 0.0;
  out->req_microsteps = target_ms;
  out->at_target = false;
}

void motion_axis_init(motion_axis_t *axis,
                      const motion_axis_cfg_t *cfg,
                      uint16_t initial_microsteps)
{
  if ((axis == NULL) || (cfg == NULL))
  {
    return;
  }
  axis->cfg = *cfg;
  axis->mode = MOTION_MODE_IDLE;
  axis->pos_u256 = 0;
  axis->target_u256 = 0;
  axis->vel_u256_s = 0.0;
  axis->vel_cmd_u256_s = 0.0;
  axis->active_dir = 0;
  axis->active_microsteps = (initial_microsteps > 0U) ? initial_microsteps : cfg->gear.fine_microsteps;
  axis->pending_microsteps = 0U;
  axis->shift_in_progress = false;
  axis->gear_shift_enabled = true;
}

void motion_axis_set_pos_deg(motion_axis_t *axis, double deg)
{
  if (axis == NULL)
  {
    return;
  }
  int64_t p = motion_deg_to_u256(&axis->cfg, deg);
  axis->pos_u256 = p;
  axis->target_u256 = p;
  axis->vel_u256_s = 0.0;
  axis->vel_cmd_u256_s = 0.0;
  axis->active_dir = 0;
}

double motion_axis_get_pos_deg(const motion_axis_t *axis)
{
  if (axis == NULL)
  {
    return 0.0;
  }
  return motion_u256_to_deg(&axis->cfg, axis->pos_u256);
}

void motion_axis_set_gear_ratio(motion_axis_t *axis, double gear_ratio)
{
  if ((axis == NULL) || (gear_ratio <= 0.0))
  {
    return;
  }
  axis->cfg.gear_ratio = gear_ratio;
  if ((axis->mode == MOTION_MODE_IDLE) || (fabs(axis->vel_u256_s) < 1e-3))
  {
    axis->target_u256 = axis->pos_u256;
    axis->vel_u256_s = 0.0;
    axis->vel_cmd_u256_s = 0.0;
  }
}

void motion_axis_set_adaptive_gear(motion_axis_t *axis, bool enable)
{
  if (axis == NULL)
  {
    return;
  }
  axis->gear_shift_enabled = enable;
}

void motion_axis_set_target_deg(motion_axis_t *axis, double target_deg)
{
  if (axis == NULL)
  {
    return;
  }

  double current_deg = motion_u256_to_deg(&axis->cfg, axis->pos_u256);
  double delta_deg;

  if (axis->cfg.el_limits_enabled)
  {
    double clamped = clamp_d(target_deg, axis->cfg.min_deg, axis->cfg.max_deg);
    delta_deg = clamped - current_deg;
  }
  else
  {
    /* Double slip ring: always take shortest path modulo 360 deg */
    delta_deg = motion_shortest_delta_deg(current_deg, target_deg);
  }

  axis->target_u256 = axis->pos_u256 + motion_deg_to_u256(&axis->cfg, delta_deg);
  axis->mode = MOTION_MODE_POSITION;
}

void motion_axis_set_target_rel_deg(motion_axis_t *axis, double delta_deg)
{
  if (axis == NULL)
  {
    return;
  }

  double eff_delta = delta_deg;
  if (axis->cfg.el_limits_enabled)
  {
    double current_deg = motion_u256_to_deg(&axis->cfg, axis->pos_u256);
    double clamped = clamp_d(current_deg + delta_deg, axis->cfg.min_deg, axis->cfg.max_deg);
    eff_delta = clamped - current_deg;
  }

  axis->target_u256 = axis->pos_u256 + motion_deg_to_u256(&axis->cfg, eff_delta);
  axis->mode = MOTION_MODE_POSITION;
}

void motion_axis_set_velocity_deg_s(motion_axis_t *axis, double vel_deg_s)
{
  if (axis == NULL)
  {
    return;
  }

  double clamped = clamp_d(vel_deg_s, -axis->cfg.max_vel_deg_s, axis->cfg.max_vel_deg_s);
  axis->vel_cmd_u256_s = clamped * motion_u256_per_deg(&axis->cfg);
  axis->mode = MOTION_MODE_VELOCITY;
}

void motion_axis_stop(motion_axis_t *axis)
{
  if (axis == NULL)
  {
    return;
  }
  axis->vel_cmd_u256_s = 0.0;
  axis->mode = MOTION_MODE_IDLE;
}

void motion_axis_on_step_pulse(motion_axis_t *axis)
{
  if (axis == NULL)
  {
    return;
  }
  int8_t dir = axis->active_dir;
  if (dir == 0)
  {
    return;
  }
  int64_t weight = step_weight_u256(axis->active_microsteps);
  axis->pos_u256 += (int64_t)dir * weight;
}

void motion_axis_confirm_gear_shift(motion_axis_t *axis, uint16_t applied_microsteps)
{
  if ((axis == NULL) || (applied_microsteps == 0U))
  {
    return;
  }
  axis->active_microsteps = applied_microsteps;
  axis->pending_microsteps = 0U;
  axis->shift_in_progress = false;
}

void motion_axis_cancel_gear_shift(motion_axis_t *axis)
{
  if (axis == NULL)
  {
    return;
  }
  axis->shift_in_progress = false;
  axis->pending_microsteps = 0U;
  axis->gear_shift_enabled = false;
}

bool motion_timer_should_retrigger(uint32_t cnt,
                                   uint16_t cur_psc,
                                   uint16_t cur_arr,
                                   uint16_t cur_ccr,
                                   uint16_t new_psc,
                                   uint16_t new_arr,
                                   bool uif_pending)
{
  if (uif_pending || (cnt <= (uint32_t)cur_ccr))
  {
    return false;
  }

  uint64_t old_per = (uint64_t)((uint32_t)cur_arr + 1U) * (uint64_t)((uint32_t)cur_psc + 1U);
  uint64_t new_per = (uint64_t)((uint32_t)new_arr + 1U) * (uint64_t)((uint32_t)new_psc + 1U);
  uint64_t elapsed = (uint64_t)cnt * (uint64_t)((uint32_t)cur_psc + 1U);

  return (new_per < old_per) && (elapsed >= new_per);
}

void motion_axis_step_1khz(motion_axis_t *axis, double dt_s, motion_axis_cmd_t *out)
{
  if ((axis == NULL) || (out == NULL) || (dt_s <= 0.0))
  {
    return;
  }

  /* Freeze pulses completely while TMC2209 MRES UART update is in flight */
  if (axis->shift_in_progress)
  {
    out->dir = 0;
    out->step_freq_hz = 0.0;
    out->req_microsteps = axis->pending_microsteps;
    out->at_target = false;
    axis->active_dir = 0;
    return;
  }

  double u256_per_deg = motion_u256_per_deg(&axis->cfg);
  double v_max = axis->cfg.max_vel_deg_s * u256_per_deg;
  double a_max = axis->cfg.max_accel_deg_s2 * u256_per_deg;
  uint16_t fine_ms = axis->cfg.gear.fine_microsteps;
  uint16_t fast_ms = axis->cfg.gear.fast_microsteps;
  bool gear_enabled = axis->gear_shift_enabled &&
                      (fast_ms > 0U) && (fine_ms > 0U) && (fast_ms < fine_ms);
  int64_t fine_weight = step_weight_u256(axis->active_microsteps);
  int64_t fast_weight = step_weight_u256(fast_ms);

  if (axis->mode == MOTION_MODE_IDLE)
  {
    axis->vel_u256_s = move_towards(axis->vel_u256_s, 0.0, a_max * dt_s);
    if (fabs(axis->vel_u256_s) < 1e-3)
    {
      axis->vel_u256_s = 0.0;
      axis->active_dir = 0;
      zero_cmd(out, true);
      return;
    }
    axis->active_dir = (axis->vel_u256_s > 0.0) ? 1 : -1;
    out->dir = axis->active_dir;
    out->step_freq_hz = fabs(axis->vel_u256_s) / (double)fine_weight;
    out->req_microsteps = 0U;
    out->at_target = false;
    return;
  }

  if (axis->mode == MOTION_MODE_VELOCITY)
  {
    double v_cmd = axis->vel_cmd_u256_s;

    if (gear_enabled)
    {
      if ((axis->active_microsteps == fine_ms) &&
          (fabs(v_cmd) > axis->cfg.gear.v_up_u256_s) &&
          (fabs(axis->vel_u256_s) <= axis->cfg.gear.v_shift_max_u256_s))
      {
        if ((axis->pos_u256 % fast_weight) == 0)
        {
          request_gear_shift(axis, fast_ms, out);
          return;
        }
        /* Crawl smoothly forward to next coarse-step aligned boundary */
        int8_t dir = (v_cmd >= 0.0) ? 1 : -1;
        axis->active_dir = dir;
        double align_v = fmin(axis->cfg.gear.v_shift_max_u256_s,
                              fmax((double)fine_weight * 20.0, fabs(axis->vel_u256_s)));
        axis->vel_u256_s = (double)dir * align_v;
        out->dir = dir;
        out->step_freq_hz = align_v / (double)fine_weight;
        out->req_microsteps = 0U;
        out->at_target = false;
        return;
      }

      if ((axis->active_microsteps == fast_ms) &&
          (fabs(v_cmd) <= axis->cfg.gear.v_down_u256_s) &&
          (fabs(axis->vel_u256_s) <= axis->cfg.gear.v_down_u256_s))
      {
        request_gear_shift(axis, fine_ms, out);
        return;
      }
    }

    axis->vel_u256_s = move_towards(axis->vel_u256_s, v_cmd, a_max * dt_s);
    if (fabs(axis->vel_u256_s) < 1e-3)
    {
      axis->vel_u256_s = 0.0;
      axis->active_dir = 0;
      zero_cmd(out, false);
      return;
    }

    axis->active_dir = (axis->vel_u256_s > 0.0) ? 1 : -1;
    out->dir = axis->active_dir;
    out->step_freq_hz = fabs(axis->vel_u256_s) / (double)fine_weight;
    out->req_microsteps = 0U;
    out->at_target = false;
    return;
  }

  /* MOTION_MODE_POSITION: trapezoidal profile with zero-step-loss gear shift */
  int64_t err_u256 = axis->target_u256 - axis->pos_u256;
  int64_t abs_err = llabs(err_u256);
  int8_t dir = (err_u256 >= 0) ? 1 : -1;

  /* Settled inside one active microstep */
  if (abs_err < fine_weight)
  {
    /* Always return to FINE gear to finish POSITION moves at full resolution */
    if (gear_enabled && (axis->active_microsteps == fast_ms))
    {
      request_gear_shift(axis, fine_ms, out);
      return;
    }
    axis->vel_u256_s = 0.0;
    axis->active_dir = 0;
    zero_cmd(out, true);
    return;
  }

  /* Adaptive microstep gear shifting */
  if (gear_enabled)
  {
    int64_t down_thresh = axis->cfg.gear.slew_err_thresh_u256 / 2;

    if ((axis->active_microsteps == fine_ms) &&
        (abs_err > axis->cfg.gear.slew_err_thresh_u256) &&
        (fabs(axis->vel_u256_s) <= axis->cfg.gear.v_shift_max_u256_s))
    {
      if ((axis->pos_u256 % fast_weight) == 0)
      {
        request_gear_shift(axis, fast_ms, out);
        return;
      }

      /* Align on next multiple of fast_weight in movement direction before shifting */
      int64_t rem = axis->pos_u256 % fast_weight;
      if (rem < 0)
      {
        rem += fast_weight;
      }
      int64_t dist_align = (dir > 0) ? (fast_weight - rem) : rem;
      double align_v = fmin(axis->cfg.gear.v_shift_max_u256_s,
                            sqrt(2.0 * a_max * (double)dist_align));
      if (align_v < (double)fine_weight)
      {
        align_v = (double)fine_weight;
      }
      if ((align_v * dt_s) > (double)dist_align)
      {
        align_v = (double)dist_align / dt_s;
      }
      axis->active_dir = dir;
      axis->vel_u256_s = (double)dir * align_v;
      out->dir = dir;
      out->step_freq_hz = align_v / (double)fine_weight;
      out->req_microsteps = 0U;
      out->at_target = false;
      return;
    }

    if ((axis->active_microsteps == fast_ms) &&
        (abs_err <= down_thresh) &&
        (fabs(axis->vel_u256_s) <= axis->cfg.gear.v_down_u256_s))
    {
      request_gear_shift(axis, fine_ms, out);
      return;
    }
  }

  /* If moving opposite to error, decelerate to zero before reversing */
  if ((axis->vel_u256_s != 0.0) &&
      (((axis->vel_u256_s > 0.0) && (dir < 0)) ||
       ((axis->vel_u256_s < 0.0) && (dir > 0))))
  {
    axis->vel_u256_s = move_towards(axis->vel_u256_s, 0.0, a_max * dt_s);
    if (fabs(axis->vel_u256_s) < 1e-3)
    {
      axis->vel_u256_s = 0.0;
      axis->active_dir = 0;
      zero_cmd(out, false);
      return;
    }
    axis->active_dir = (axis->vel_u256_s > 0.0) ? 1 : -1;
    out->dir = axis->active_dir;
    out->step_freq_hz = fabs(axis->vel_u256_s) / (double)fine_weight;
    out->req_microsteps = 0U;
    out->at_target = false;
    return;
  }

  /* Trapezoidal velocity limit from stopping distance v = sqrt(2 * a * d) */
  double v_brake = sqrt(2.0 * a_max * (double)abs_err);
  double v_target = fmin(v_max, v_brake);

  /* Keep cruising capped on FINE gear when shift is unavailable */
  double v_cur = fabs(axis->vel_u256_s);
  double v_next;
  if (v_target < v_cur)
  {
    v_next = v_target;
  }
  else
  {
    v_next = fmin(v_target, v_cur + (a_max * dt_s));
  }

  /* Prevent discrete-tick overshoot on final approach */
  if ((v_next * dt_s) > (double)abs_err)
  {
    v_next = (double)abs_err / dt_s;
  }

  if (v_next < 1e-3)
  {
    axis->vel_u256_s = 0.0;
    axis->active_dir = 0;
    zero_cmd(out, false);
    return;
  }

  axis->active_dir = dir;
  axis->vel_u256_s = (double)dir * v_next;
  out->dir = dir;
  out->step_freq_hz = v_next / (double)fine_weight;
  out->req_microsteps = 0U;
  out->at_target = false;
}

bool motion_freq_to_timer_arr(double freq_hz,
                              uint32_t tim_clk_hz,
                              uint16_t *psc_out,
                              uint16_t *arr_out)
{
  if ((psc_out == NULL) || (arr_out == NULL) || (freq_hz <= 0.0) || (tim_clk_hz == 0U))
  {
    return false;
  }

  double total_div = (double)tim_clk_hz / freq_hz;
  if ((total_div < 2.0) || (total_div > (65536.0 * 65536.0)))
  {
    return false;
  }

  double psc_d = ceil(total_div / 65536.0) - 1.0;
  if (psc_d < 0.0)
  {
    psc_d = 0.0;
  }
  if (psc_d > 65535.0)
  {
    return false;
  }

  uint32_t psc = (uint32_t)psc_d;
  double arr_d = floor((total_div / (double)(psc + 1U)) + 0.5) - 1.0;
  if (arr_d < 1.0)
  {
    arr_d = 1.0;
  }
  if (arr_d > 65535.0)
  {
    if (psc >= 65535U)
    {
      return false;
    }
    psc++;
    arr_d = floor((total_div / (double)(psc + 1U)) + 0.5) - 1.0;
    if ((arr_d < 1.0) || (arr_d > 65535.0))
    {
      return false;
    }
  }

  *psc_out = (uint16_t)psc;
  *arr_out = (uint16_t)arr_d;
  return true;
}

uint32_t motion_calc_tpwmthrs(double switch_fullsteps_per_sec, uint32_t f_clk_hz)
{
  if ((switch_fullsteps_per_sec <= 0.0) || (f_clk_hz == 0U))
  {
    return 0U;
  }

  double tstep = (double)f_clk_hz / (switch_fullsteps_per_sec * MOTION_U256_PER_FULL_STEP);
  if (tstep < 1.0)
  {
    return 1U;
  }
  if (tstep >= (double)0x000FFFFFUL)
  {
    return 0x000FFFFFUL;
  }
  return (uint32_t)(tstep + 0.5);
}
