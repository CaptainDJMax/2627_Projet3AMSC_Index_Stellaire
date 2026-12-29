#ifndef MOTION_PID_H
#define MOTION_PID_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  double kp;
  double ki;
  double kd;
  double deadband_deg;   /* Default ~0.7 deg to suppress BNO055 jitter */
  double max_vel_deg_s;  /* Output velocity clamp (deg/s) */
  double integral_limit; /* Integrator anti-windup clamp */
  double d_filter_alpha; /* Low-pass factor in (0, 1] for derivative term */
} motion_pid_cfg_t;

typedef struct {
  motion_pid_cfg_t cfg;
  double integral;
  double prev_err;
  double deriv_filt;
  bool   has_prev;
} motion_pid_t;

void motion_pid_init(motion_pid_t *pid, const motion_pid_cfg_t *cfg);
void motion_pid_reset(motion_pid_t *pid);
double motion_pid_step(motion_pid_t *pid, double err_deg, double dt_s);

#ifdef __cplusplus
}
#endif

#endif /* MOTION_PID_H */
