#include "tasks/task_motion.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "bsp/bsp_stepper.h"
#include "bsp/bsp_tim7.h"
#include "bsp/bsp_tmc_uart.h"
#include "drivers/tmc2209.h"
#include "motion/kinematics.h"
#include "motion/mech_config.h"
#include "motion/motion_axis.h"
#include "motion/motion_pid.h"
#include "task.h"
#include "tasks/app_state.h"

#define MOTION_DT_S           0.001
#define MOTION_PID_PERIOD_MS  20U  /* 50 Hz */
#define MOTION_DIAG_PERIOD_MS 500U
#define MOTION_TMC_RETRY_MS   2000U
#define MOTION_FINE_MS        64U
#define MOTION_FAST_MS        8U

static motion_axis_t      s_axis[MOTION_AXIS_COUNT];
static tmc2209_dev_t      s_tmc[MOTION_AXIS_COUNT];
static bool               s_tmc_ok[MOTION_AXIS_COUNT];
static tmc2209_status_t   s_tmc_err[MOTION_AXIS_COUNT];
static bool               s_axis_enabled[MOTION_AXIS_COUNT];
static motion_pid_t       s_pid[MOTION_AXIS_COUNT];
static tmc_chopper_mode_t s_chopper_mode = TMC_CHOP_AUTO;
static bool               s_silent_downshift_pending[MOTION_AXIS_COUNT];

static TaskHandle_t  s_motion_handle = NULL;

static void on_step_az(void *ctx)
{
  (void)ctx;
  motion_axis_on_step_pulse(&s_axis[MOTION_AXIS_AZ]);
}

static void on_step_el(void *ctx)
{
  (void)ctx;
  motion_axis_on_step_pulse(&s_axis[MOTION_AXIS_EL]);
}

static void on_tim7_tick(void *ctx)
{
  (void)ctx;
  if (s_motion_handle != NULL)
  {
    BaseType_t hpw = pdFALSE;
    vTaskNotifyGiveFromISR(s_motion_handle, &hpw);
    portYIELD_FROM_ISR(hpw);
  }
}

static double calc_gear_ratio(uint16_t in_teeth, uint16_t out_teeth)
{
  if ((in_teeth == 0U) || (out_teeth == 0U))
  {
    return MECH_DEFAULT_GEAR_RATIO;
  }
  return (double)out_teeth / (double)in_teeth;
}

static void init_tmc_driver(motion_axis_id_t id)
{
  const bool is_az = (id == MOTION_AXIS_AZ);
  const tmc2209_bus_t *bus = is_az
      ? BSP_TmcUart_GetAzBus()
      : BSP_TmcUart_GetElBus();

  tmc2209_config_t cfg = {
    .bus         = bus,
    .addr        = 0U,
    .rsense_mohm = TMC2209_DEFAULT_RSENSE_MOHM,
    .irun_ma     = is_az ? MECH_AZ_IRUN_MA : MECH_EL_IRUN_MA,
    .ihold_ma    = is_az ? MECH_AZ_IHOLD_MA : MECH_EL_IHOLD_MA,
    .iholddelay  = TMC2209_DEFAULT_IHOLDDELAY,
    .tpowerdown  = TMC2209_DEFAULT_TPOWERDOWN,
    .microsteps  = MOTION_FINE_MS,
    .tpwmthrs    = motion_calc_tpwmthrs(is_az ? MECH_AZ_TPWMTHRS_FS_S : MECH_EL_TPWMTHRS_FS_S,
                                        MOTION_TMC_EXT_CLK_HZ),
    .invert_dir  = false,
    .intpol_256  = true
  };

  s_tmc_err[id] = tmc2209_init(&s_tmc[id], &cfg);
  s_tmc_ok[id] = (s_tmc_err[id] == TMC2209_OK);
}

static void apply_chopper_mode(tmc_chopper_mode_t mode)
{
  s_chopper_mode = mode;
  for (uint32_t i = 0U; i < (uint32_t)MOTION_AXIS_COUNT; i++)
  {
    const bool is_az = (i == (uint32_t)MOTION_AXIS_AZ);
    const bool allow_adaptive = s_tmc_ok[i] && (mode != TMC_CHOP_SILENT);
    motion_axis_set_adaptive_gear(&s_axis[i], allow_adaptive);

    if (!s_tmc_ok[i])
    {
      continue;
    }

    tmc2209_status_t st = TMC2209_OK;
    if (mode == TMC_CHOP_SILENT)
    {
      st = tmc2209_set_spreadcycle(&s_tmc[i], false);
      if (st == TMC2209_OK)
      {
        st = tmc2209_set_tpwmthrs(&s_tmc[i], 0U);
      }
      if ((st == TMC2209_OK) &&
          (s_axis[i].active_microsteps != MOTION_FINE_MS))
      {
        if (fabs(s_axis[i].vel_u256_s) < 1.0)
        {
          st = tmc2209_set_microsteps(&s_tmc[i], MOTION_FINE_MS);
          if (st == TMC2209_OK)
          {
            motion_axis_confirm_gear_shift(&s_axis[i], MOTION_FINE_MS);
          }
          s_silent_downshift_pending[i] = false;
        }
        else
        {
          s_silent_downshift_pending[i] = true;
        }
      }
      else
      {
        s_silent_downshift_pending[i] = false;
      }
    }
    else if (mode == TMC_CHOP_SPREAD)
    {
      s_silent_downshift_pending[i] = false;
      st = tmc2209_set_spreadcycle(&s_tmc[i], true);
      if (st == TMC2209_OK)
      {
        st = tmc2209_set_tpwmthrs(&s_tmc[i], 0U);
      }
    }
    else /* TMC_CHOP_AUTO */
    {
      s_silent_downshift_pending[i] = false;
      uint32_t thrs = motion_calc_tpwmthrs(
          is_az ? MECH_AZ_TPWMTHRS_FS_S : MECH_EL_TPWMTHRS_FS_S,
          MOTION_TMC_EXT_CLK_HZ);
      st = tmc2209_set_spreadcycle(&s_tmc[i], false);
      if (st == TMC2209_OK)
      {
        st = tmc2209_set_tpwmthrs(&s_tmc[i], thrs);
      }
    }

    if (st != TMC2209_OK)
    {
      s_tmc_err[i] = st;
      s_tmc_ok[i] = false;
      s_silent_downshift_pending[i] = false;
      motion_axis_set_adaptive_gear(&s_axis[i], false);
    }
  }
}

static motion_axis_cfg_t make_axis_cfg(motion_axis_id_t id, double gear_ratio)
{
  const bool is_az = (id == MOTION_AXIS_AZ);
  motion_axis_cfg_t cfg = {
    .full_steps_per_rev = is_az ? MECH_AZ_FULL_STEPS_PER_REV : MECH_EL_FULL_STEPS_PER_REV,
    .gear_ratio         = gear_ratio,
    .max_vel_deg_s      = is_az ? MECH_AZ_MAX_VEL_DEG_S : MECH_EL_MAX_VEL_DEG_S,
    .max_accel_deg_s2   = is_az ? MECH_AZ_MAX_ACCEL_DEG_S2 : MECH_EL_MAX_ACCEL_DEG_S2,
    .el_limits_enabled  = false, /* Double slip ring */
    .min_deg            = -90.0,
    .max_deg            = 90.0,
    .gear = {
      .fine_microsteps      = MOTION_FINE_MS,
      .fast_microsteps      = MOTION_FAST_MS,
      .v_up_u256_s          = 2500.0,
      .v_down_u256_s        = 1500.0,
      .v_shift_max_u256_s   = 3000.0,
      .slew_err_thresh_u256 = 12800 /* 15.0 deg at 400 steps/rev * 3.0:1 (853.33 u256/deg) */
    }
  };
  return cfg;
}

void TaskMotion_Run(void *arg)
{
  (void)arg;
  s_motion_handle = xTaskGetCurrentTaskHandle();

  app_config_t app_cfg;
  AppState_GetConfig(&app_cfg);

  motion_axis_cfg_t az_cfg = make_axis_cfg(MOTION_AXIS_AZ,
                                           calc_gear_ratio(app_cfg.az_in_teeth, app_cfg.az_out_teeth));
  motion_axis_cfg_t el_cfg = make_axis_cfg(MOTION_AXIS_EL,
                                           calc_gear_ratio(app_cfg.el_in_teeth, app_cfg.el_out_teeth));

  motion_axis_init(&s_axis[MOTION_AXIS_AZ], &az_cfg, MOTION_FINE_MS);
  motion_axis_init(&s_axis[MOTION_AXIS_EL], &el_cfg, MOTION_FINE_MS);
  motion_pid_init(&s_pid[MOTION_AXIS_AZ], &app_cfg.pid_az);
  motion_pid_init(&s_pid[MOTION_AXIS_EL], &app_cfg.pid_el);

  /* Power stages stay disabled until explicitly enabled or commanded */
  BSP_Stepper_SetEnable(MOTION_AXIS_AZ, false);
  BSP_Stepper_SetEnable(MOTION_AXIS_EL, false);
  s_axis_enabled[MOTION_AXIS_AZ] = false;
  s_axis_enabled[MOTION_AXIS_EL] = false;

  init_tmc_driver(MOTION_AXIS_AZ);
  init_tmc_driver(MOTION_AXIS_EL);
  apply_chopper_mode(s_chopper_mode);

  BSP_Stepper_RegisterStepCallback(MOTION_AXIS_AZ, on_step_az, NULL);
  BSP_Stepper_RegisterStepCallback(MOTION_AXIS_EL, on_step_el, NULL);
  BSP_TIM7_RegisterCallback(on_tim7_tick, NULL);

  ctrl_mode_t   ctrl_mode = CTRL_MODE_STEP_TRACKING;
  bool          pid_active = false;
  double        sky_target_az = 0.0;
  double        sky_target_el = 0.0;
  motion_quat_t q_base_ref = { 1.0, 0.0, 0.0, 0.0 };
  bool          fault_latched = false;
  uint32_t      tick_div = 0U;

  app_motion_snapshot_t snap = {0};

  for (;;)
  {
    /* Wait for 1 kHz TIM7 notification (timeout guards heartbeat) */
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20U));
    tick_div++;

    /* 1. Check latched DIAG fault mask from TIM7 1 kHz polling */
    uint32_t diag_fault = BSP_TIM7_GetDiagFaultMask();
    if ((diag_fault != 0U) && !fault_latched)
    {
      fault_latched = true;
      pid_active = false;
      BSP_Stepper_SetEnable(MOTION_AXIS_AZ, false);
      BSP_Stepper_SetEnable(MOTION_AXIS_EL, false);
      s_axis_enabled[MOTION_AXIS_AZ] = false;
      s_axis_enabled[MOTION_AXIS_EL] = false;
      motion_axis_stop(&s_axis[MOTION_AXIS_AZ]);
      motion_axis_stop(&s_axis[MOTION_AXIS_EL]);

      if (s_tmc_ok[MOTION_AXIS_AZ])
      {
        (void)tmc2209_read_diag(&s_tmc[MOTION_AXIS_AZ], &snap.diag_az);
      }
      if (s_tmc_ok[MOTION_AXIS_EL])
      {
        (void)tmc2209_read_diag(&s_tmc[MOTION_AXIS_EL], &snap.diag_el);
      }
    }

    /* 2. Drain command queue */
    motion_cmd_t cmd;
    while (xQueueReceive(g_motion_cmd_queue, &cmd, 0U) == pdTRUE)
    {
      switch (cmd.type)
      {
        case MOTION_CMD_GOTO_AZALT:
          if (!fault_latched)
          {
            if (cmd.set_chopper)
            {
              apply_chopper_mode(cmd.chopper_mode);
            }
            sky_target_az = motion_wrap_360(cmd.az_deg);
            sky_target_el = motion_wrap_360(cmd.el_deg);
            double mech_az = sky_target_az;
            double mech_el = sky_target_el;
            if (ctrl_mode == CTRL_MODE_STEP_TRACKING)
            {
              motion_sky_to_base_azalt(q_base_ref, sky_target_az, sky_target_el, &mech_az, &mech_el);
            }
            if (!s_axis_enabled[MOTION_AXIS_AZ])
            {
              BSP_Stepper_SetEnable(MOTION_AXIS_AZ, true);
              s_axis_enabled[MOTION_AXIS_AZ] = true;
            }
            if (!s_axis_enabled[MOTION_AXIS_EL])
            {
              BSP_Stepper_SetEnable(MOTION_AXIS_EL, true);
              s_axis_enabled[MOTION_AXIS_EL] = true;
            }
            taskENTER_CRITICAL();
            motion_axis_set_target_deg(&s_axis[MOTION_AXIS_AZ], mech_az);
            motion_axis_set_target_deg(&s_axis[MOTION_AXIS_EL], mech_el);
            taskEXIT_CRITICAL();
            pid_active = true;
          }
          break;

        case MOTION_CMD_MOVE_REL:
          if (!fault_latched)
          {
            pid_active = false;
            if (cmd.set_chopper)
            {
              apply_chopper_mode(cmd.chopper_mode);
            }
            if (!s_axis_enabled[MOTION_AXIS_AZ])
            {
              BSP_Stepper_SetEnable(MOTION_AXIS_AZ, true);
              s_axis_enabled[MOTION_AXIS_AZ] = true;
            }
            if (!s_axis_enabled[MOTION_AXIS_EL])
            {
              BSP_Stepper_SetEnable(MOTION_AXIS_EL, true);
              s_axis_enabled[MOTION_AXIS_EL] = true;
            }
            taskENTER_CRITICAL();
            motion_axis_set_target_rel_deg(&s_axis[MOTION_AXIS_AZ], cmd.az_deg);
            motion_axis_set_target_rel_deg(&s_axis[MOTION_AXIS_EL], cmd.el_deg);
            sky_target_az = motion_wrap_360(motion_u256_to_deg(&s_axis[MOTION_AXIS_AZ].cfg,
                                                               s_axis[MOTION_AXIS_AZ].target_u256));
            sky_target_el = motion_wrap_360(motion_u256_to_deg(&s_axis[MOTION_AXIS_EL].cfg,
                                                               s_axis[MOTION_AXIS_EL].target_u256));
            taskEXIT_CRITICAL();
          }
          break;

        case MOTION_CMD_STOP:
          pid_active = false;
          motion_axis_stop(&s_axis[MOTION_AXIS_AZ]);
          motion_axis_stop(&s_axis[MOTION_AXIS_EL]);
          motion_pid_reset(&s_pid[MOTION_AXIS_AZ]);
          motion_pid_reset(&s_pid[MOTION_AXIS_EL]);
          break;

        case MOTION_CMD_SET_MODE:
          ctrl_mode = cmd.mode;
          motion_pid_reset(&s_pid[MOTION_AXIS_AZ]);
          motion_pid_reset(&s_pid[MOTION_AXIS_EL]);
          break;

        case MOTION_CMD_SET_CHOPPER:
          apply_chopper_mode(cmd.chopper_mode);
          break;

        case MOTION_CMD_SET_BASE_QUAT:
          q_base_ref = motion_quat_normalize(cmd.q_base);
          break;

        case MOTION_CMD_ZERO_POS:
          pid_active = false;
          taskENTER_CRITICAL();
          motion_axis_set_pos_deg(&s_axis[MOTION_AXIS_AZ], 0.0);
          motion_axis_set_pos_deg(&s_axis[MOTION_AXIS_EL], 0.0);
          taskEXIT_CRITICAL();
          sky_target_az = 0.0;
          sky_target_el = 0.0;
          break;

        case MOTION_CMD_SET_ENABLE:
          if (!fault_latched)
          {
            if (!cmd.enable)
            {
              pid_active = false;
            }
            BSP_Stepper_SetEnable(MOTION_AXIS_AZ, cmd.enable);
            BSP_Stepper_SetEnable(MOTION_AXIS_EL, cmd.enable);
            s_axis_enabled[MOTION_AXIS_AZ] = cmd.enable;
            s_axis_enabled[MOTION_AXIS_EL] = cmd.enable;
          }
          break;

        case MOTION_CMD_UPDATE_GEAR:
          motion_axis_set_gear_ratio(&s_axis[MOTION_AXIS_AZ],
                                     calc_gear_ratio(cmd.az_in_teeth, cmd.az_out_teeth));
          motion_axis_set_gear_ratio(&s_axis[MOTION_AXIS_EL],
                                     calc_gear_ratio(cmd.el_in_teeth, cmd.el_out_teeth));
          break;

        case MOTION_CMD_CLEAR_FAULT:
          BSP_TIM7_ClearDiagFaultMask();
          fault_latched = false;
          diag_fault = 0U;
          break;
      }
    }

    /* 3. Bonus BNO055 dynamic compensation mode (50 Hz) */
    if ((ctrl_mode == CTRL_MODE_BNO_PID) && pid_active && !fault_latched &&
        ((tick_div % MOTION_PID_PERIOD_MS) == 0U))
    {
      AppState_GetConfig(&app_cfg);
      app_imu_snapshot_t imu;
      AppState_GetImuSnapshot(&imu);

      if (app_cfg.imu_f_enabled && imu.imu_f_ok)
      {
        /* Closed-loop PID on IMU-F pointing vector (arm forward = +Y local) */
        motion_vec3_t arm_fwd = { 0.0, 1.0, 0.0 };
        motion_vec3_t arm_earth = motion_quat_rotate_vec3(imu.q_f, arm_fwd);
        double cur_az = 0.0, cur_el = 0.0;
        motion_vec3_to_azalt(arm_earth, &cur_az, &cur_el);

        double err_az = motion_shortest_delta_deg(cur_az, sky_target_az);
        double err_el = motion_shortest_delta_deg(cur_el, sky_target_el);
        double dt_pid = (double)MOTION_PID_PERIOD_MS / 1000.0;

        double vel_az = motion_pid_step(&s_pid[MOTION_AXIS_AZ], err_az, dt_pid);
        double vel_el = motion_pid_step(&s_pid[MOTION_AXIS_EL], err_el, dt_pid);
        taskENTER_CRITICAL();
        motion_axis_set_velocity_deg_s(&s_axis[MOTION_AXIS_AZ], vel_az);
        motion_axis_set_velocity_deg_s(&s_axis[MOTION_AXIS_EL], vel_el);
        taskEXIT_CRITICAL();
      }
      else if (app_cfg.imu_m_enabled && imu.imu_m_ok)
      {
        /* Feedforward compensation using IMU-M alone when arm IMU is disabled */
        double mech_az = sky_target_az;
        double mech_el = sky_target_el;
        motion_sky_to_base_azalt(imu.q_m, sky_target_az, sky_target_el, &mech_az, &mech_el);
        taskENTER_CRITICAL();
        motion_axis_set_target_deg(&s_axis[MOTION_AXIS_AZ], mech_az);
        motion_axis_set_target_deg(&s_axis[MOTION_AXIS_EL], mech_el);
        taskEXIT_CRITICAL();
      }
    }

    /* 4. Run 1 kHz motion planner + adaptive microstepping on both axes */
    bool at_target[MOTION_AXIS_COUNT] = { true, true };
    for (uint32_t i = 0U; i < (uint32_t)MOTION_AXIS_COUNT; i++)
    {
      if (s_silent_downshift_pending[i])
      {
        if (!s_tmc_ok[i])
        {
          s_silent_downshift_pending[i] = false;
        }
        else if (fabs(s_axis[i].vel_u256_s) < 1.0)
        {
          BSP_Stepper_ApplyCmd((motion_axis_id_t)i, 0, 0.0);
          tmc2209_status_t st = tmc2209_set_microsteps(&s_tmc[i], MOTION_FINE_MS);
          if (st == TMC2209_OK)
          {
            motion_axis_confirm_gear_shift(&s_axis[i], MOTION_FINE_MS);
          }
          else
          {
            s_tmc_err[i] = st;
            s_tmc_ok[i] = false;
          }
          s_silent_downshift_pending[i] = false;
          at_target[i] = false;
          continue;
        }
      }

      motion_axis_cmd_t out = {0};
      taskENTER_CRITICAL();
      motion_axis_step_1khz(&s_axis[i], MOTION_DT_S, &out);
      taskEXIT_CRITICAL();
      at_target[i] = out.at_target;

      if (out.req_microsteps != 0U)
      {
        BSP_Stepper_ApplyCmd((motion_axis_id_t)i, 0, 0.0);
        if (s_tmc_ok[i])
        {
          tmc2209_status_t st = tmc2209_set_microsteps(&s_tmc[i], out.req_microsteps);
          if (st == TMC2209_OK)
          {
            motion_axis_confirm_gear_shift(&s_axis[i], out.req_microsteps);
          }
          else
          {
            s_tmc_err[i] = st;
            s_tmc_ok[i] = false;
            motion_axis_cancel_gear_shift(&s_axis[i]);
          }
        }
        else
        {
          motion_axis_cancel_gear_shift(&s_axis[i]);
        }
      }
      else if (!fault_latched && s_axis_enabled[i])
      {
        BSP_Stepper_ApplyCmd((motion_axis_id_t)i, out.dir, out.step_freq_hz);
      }
      else
      {
        BSP_Stepper_ApplyCmd((motion_axis_id_t)i, 0, 0.0);
      }
    }

    /* 5. Periodic TMC init retry (if +20V came up after boot) and diag refresh */
    if ((tick_div % MOTION_TMC_RETRY_MS) == 0U)
    {
      bool any_reinit = false;
      for (uint32_t i = 0U; i < (uint32_t)MOTION_AXIS_COUNT; i++)
      {
        if (!s_tmc_ok[i] && (fabs(s_axis[i].vel_u256_s) < 1.0))
        {
          init_tmc_driver((motion_axis_id_t)i);
          if (s_tmc_ok[i])
          {
            any_reinit = true;
            tmc2209_status_t st = tmc2209_set_microsteps(&s_tmc[i], s_axis[i].active_microsteps);
            if (st != TMC2209_OK)
            {
              s_tmc_err[i] = st;
              s_tmc_ok[i] = false;
            }
          }
        }
      }
      if (any_reinit)
      {
        apply_chopper_mode(s_chopper_mode);
      }
    }

    if ((tick_div % MOTION_DIAG_PERIOD_MS) == 0U)
    {
      if (s_tmc_ok[MOTION_AXIS_AZ] && (fabs(s_axis[MOTION_AXIS_AZ].vel_u256_s) < 50.0))
      {
        (void)tmc2209_read_diag(&s_tmc[MOTION_AXIS_AZ], &snap.diag_az);
      }
      if (s_tmc_ok[MOTION_AXIS_EL] && (fabs(s_axis[MOTION_AXIS_EL].vel_u256_s) < 50.0))
      {
        (void)tmc2209_read_diag(&s_tmc[MOTION_AXIS_EL], &snap.diag_el);
      }
    }

    if ((tick_div % 20U) == 0U)
    {
      int64_t az_u256_copy;
      int64_t el_u256_copy;
      double az_deg_copy;
      double el_deg_copy;
      taskENTER_CRITICAL();
      az_u256_copy = s_axis[MOTION_AXIS_AZ].pos_u256;
      el_u256_copy = s_axis[MOTION_AXIS_EL].pos_u256;
      az_deg_copy  = motion_u256_to_deg(&s_axis[MOTION_AXIS_AZ].cfg, az_u256_copy);
      el_deg_copy  = motion_u256_to_deg(&s_axis[MOTION_AXIS_EL].cfg, el_u256_copy);
      taskEXIT_CRITICAL();

      snap.az_deg          = motion_wrap_360(az_deg_copy);
      snap.el_deg          = motion_wrap_360(el_deg_copy);
      snap.az_u256         = az_u256_copy;
      snap.el_u256         = el_u256_copy;
      snap.target_az_deg   = sky_target_az;
      snap.target_el_deg   = sky_target_el;
      snap.az_microsteps   = s_axis[MOTION_AXIS_AZ].active_microsteps;
      snap.el_microsteps   = s_axis[MOTION_AXIS_EL].active_microsteps;
      snap.az_enabled      = s_axis_enabled[MOTION_AXIS_AZ];
      snap.el_enabled      = s_axis_enabled[MOTION_AXIS_EL];
      snap.az_at_target    = at_target[MOTION_AXIS_AZ];
      snap.el_at_target    = at_target[MOTION_AXIS_EL];
      snap.ctrl_mode       = ctrl_mode;
      snap.chopper_mode    = s_chopper_mode;
      snap.tmc_az_ok       = s_tmc_ok[MOTION_AXIS_AZ];
      snap.tmc_el_ok       = s_tmc_ok[MOTION_AXIS_EL];
      snap.tmc_az_err      = s_tmc_err[MOTION_AXIS_AZ];
      snap.tmc_el_err      = s_tmc_err[MOTION_AXIS_EL];
      snap.diag_fault_mask = diag_fault;
      snap.update_tick     = xTaskGetTickCount();
      AppState_SetMotionSnapshot(&snap);

      AppState_HeartbeatKick(HB_MOTION_BIT);
    }
  }
}
