#include "motion/motion_pid.h"

#include <math.h>
#include <stddef.h>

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

void motion_pid_init(motion_pid_t *pid, const motion_pid_cfg_t *cfg)
{
  if ((pid == NULL) || (cfg == NULL))
  {
    return;
  }
  pid->cfg = *cfg;
  if ((pid->cfg.d_filter_alpha <= 0.0) || (pid->cfg.d_filter_alpha > 1.0))
  {
    pid->cfg.d_filter_alpha = 1.0;
  }
  if (pid->cfg.deadband_deg < 0.0)
  {
    pid->cfg.deadband_deg = 0.0;
  }
  if (pid->cfg.max_vel_deg_s < 0.0)
  {
    pid->cfg.max_vel_deg_s = 0.0;
  }
  if (pid->cfg.integral_limit < 0.0)
  {
    pid->cfg.integral_limit = 0.0;
  }
  motion_pid_reset(pid);
}

void motion_pid_reset(motion_pid_t *pid)
{
  if (pid == NULL)
  {
    return;
  }
  pid->integral = 0.0;
  pid->prev_err = 0.0;
  pid->deriv_filt = 0.0;
  pid->has_prev = false;
}

double motion_pid_step(motion_pid_t *pid, double err_deg, double dt_s)
{
  if ((pid == NULL) || (dt_s <= 0.0))
  {
    return 0.0;
  }

  /* Deadband freezes integrator and suppresses jitter from BNO055 noise */
  if (fabs(err_deg) <= pid->cfg.deadband_deg)
  {
    pid->prev_err = err_deg;
    pid->deriv_filt = 0.0;
    pid->has_prev = true;
    return 0.0;
  }

  double p_term = pid->cfg.kp * err_deg;

  double d_raw = 0.0;
  if (pid->has_prev)
  {
    d_raw = (err_deg - pid->prev_err) / dt_s;
  }
  pid->deriv_filt += pid->cfg.d_filter_alpha * (d_raw - pid->deriv_filt);
  double d_term = pid->cfg.kd * pid->deriv_filt;

  double new_integral = clamp_d(pid->integral + (err_deg * dt_s),
                                -pid->cfg.integral_limit,
                                 pid->cfg.integral_limit);
  double i_term = pid->cfg.ki * new_integral;

  double out_unsat = p_term + i_term + d_term;
  double out = clamp_d(out_unsat, -pid->cfg.max_vel_deg_s, pid->cfg.max_vel_deg_s);

  /* Conditional integration anti-windup */
  if ((out == out_unsat) ||
      ((out_unsat > out) && (err_deg < 0.0)) ||
      ((out_unsat < out) && (err_deg > 0.0)))
  {
    pid->integral = new_integral;
  }

  pid->prev_err = err_deg;
  pid->has_prev = true;
  return out;
}
