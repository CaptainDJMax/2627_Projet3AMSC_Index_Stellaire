#include "tasks/task_supervisor.h"

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "bsp/bsp_flash_cfg.h"
#include "bsp/bsp_rtc.h"
#include "task.h"
#include "tasks/app_state.h"

void TaskSupervisor_Run(void *arg)
{
  (void)arg;

  app_config_t cfg;
  AppState_GetConfig(&cfg);

  app_system_snapshot_t sys = {
    .fsm          = FSM_IDLE,
    .ctrl_mode    = CTRL_MODE_STEP_TRACKING,
    .time_valid   = BSP_RTC_IsTimeValid(),
    .site_valid   = cfg.last_pos_valid,
    .site_lat_deg = cfg.last_lat_deg,
    .site_lon_deg = cfg.last_lon_deg,
    .site_alt_m   = cfg.last_alt_m,
    .fault_code   = 0U
  };
  AppState_SetSystemSnapshot(&sys);

  bool parking_in_progress = false;

  for (;;)
  {
    sup_cmd_t cmd;
    while (xQueueReceive(g_sup_cmd_queue, &cmd, pdMS_TO_TICKS(50U)) == pdTRUE)
    {
      AppState_GetConfig(&cfg);

      switch (cmd.type)
      {
        case SUP_CMD_GOTO_AZALT:
          if (sys.fsm != FSM_FAULT)
          {
            parking_in_progress = false;
            motion_cmd_t mcmd = {
              .type         = MOTION_CMD_GOTO_AZALT,
              .az_deg       = cmd.az_deg,
              .el_deg       = cmd.el_deg,
              .set_chopper  = cmd.set_chopper,
              .chopper_mode = cmd.chopper_mode
            };
            (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
            sys.fsm = FSM_SLEWING;
          }
          break;

        case SUP_CMD_MOVE_REL:
          if (sys.fsm != FSM_FAULT)
          {
            parking_in_progress = false;
            motion_cmd_t mcmd = {
              .type         = MOTION_CMD_MOVE_REL,
              .az_deg       = cmd.az_deg,
              .el_deg       = cmd.el_deg,
              .set_chopper  = cmd.set_chopper,
              .chopper_mode = cmd.chopper_mode
            };
            (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
            sys.fsm = FSM_SLEWING;
          }
          break;

        case SUP_CMD_PARK:
          if (sys.fsm != FSM_FAULT)
          {
            parking_in_progress = true;
            motion_cmd_t mcmd = {
              .type   = MOTION_CMD_GOTO_AZALT,
              .az_deg = cfg.park_az_deg,
              .el_deg = cfg.park_el_deg
            };
            (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
            sys.fsm = FSM_SLEWING;
          }
          break;

        case SUP_CMD_STOP:
        {
          parking_in_progress = false;
          motion_cmd_t mcmd = { .type = MOTION_CMD_STOP };
          (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
          if (sys.fsm != FSM_FAULT)
          {
            sys.fsm = FSM_IDLE;
          }
          break;
        }

        case SUP_CMD_CALIBRATE:
          if (sys.fsm != FSM_FAULT)
          {
            parking_in_progress = false;
            sys.fsm = FSM_CALIBRATING;
            AppState_SetSystemSnapshot(&sys);

            app_imu_snapshot_t imu;
            AppState_GetImuSnapshot(&imu);
            if (cfg.imu_m_enabled && imu.imu_m_ok)
            {
              motion_cmd_t mcmd = {
                .type   = MOTION_CMD_SET_BASE_QUAT,
                .q_base = imu.q_m
              };
              (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
            }
            imu_cmd_t icmd = { .type = IMU_CMD_CAPTURE_OFFSETS };
            (void)xQueueSend(g_imu_cmd_queue, &icmd, 0U);
            vTaskDelay(pdMS_TO_TICKS(50U));
            sys.fsm = FSM_IDLE;
          }
          break;

        case SUP_CMD_SET_MODE:
        {
          sys.ctrl_mode = cmd.mode;
          motion_cmd_t mcmd = {
            .type = MOTION_CMD_SET_MODE,
            .mode = cmd.mode
          };
          (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
          break;
        }

        case SUP_CMD_SET_CHOPPER:
        {
          motion_cmd_t mcmd = {
            .type         = MOTION_CMD_SET_CHOPPER,
            .set_chopper  = true,
            .chopper_mode = cmd.chopper_mode
          };
          (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
          break;
        }

        case SUP_CMD_TIP_POWER:
        {
          imu_cmd_t icmd = {
            .type   = IMU_CMD_SET_TIP_POWER,
            .en_3v3 = cmd.flag_a,
            .en_5v  = cmd.flag_b
          };
          (void)xQueueSend(g_imu_cmd_queue, &icmd, 0U);
          break;
        }

        case SUP_CMD_TIME_SYNC:
          if (BSP_RTC_SetUtc(&cmd.utc) == HAL_OK)
          {
            sys.time_valid = true;
          }
          if (cmd.pos_provided)
          {
            sys.site_lat_deg   = cmd.lat_deg;
            sys.site_lon_deg   = cmd.lon_deg;
            sys.site_alt_m     = cmd.alt_m;
            sys.site_valid     = true;
            cfg.last_lat_deg   = cmd.lat_deg;
            cfg.last_lon_deg   = cmd.lon_deg;
            cfg.last_alt_m     = cmd.alt_m;
            cfg.last_pos_valid = true;
            AppState_SetConfig(&cfg);
          }
          break;

        case SUP_CMD_SET_SENSOR_CFG:
          if (cmd.sensor_id == SENSOR_IMU_M)
          {
            cfg.imu_m_enabled = cmd.flag_a;
          }
          else if (cmd.sensor_id == SENSOR_IMU_F)
          {
            cfg.imu_f_enabled = cmd.flag_a;
          }
          else if (cmd.sensor_id == SENSOR_GNSS)
          {
            cfg.gnss_enabled = cmd.flag_a;
          }
          AppState_SetConfig(&cfg);
          {
            imu_cmd_t icmd = { .type = IMU_CMD_REINIT };
            (void)xQueueSend(g_imu_cmd_queue, &icmd, 0U);
          }
          break;

        case SUP_CMD_SET_GEAR:
          if ((cmd.in_teeth > 0U) && (cmd.out_teeth > 0U))
          {
            if (cmd.axis_id == MOTION_AXIS_AZ)
            {
              cfg.az_in_teeth  = cmd.in_teeth;
              cfg.az_out_teeth = cmd.out_teeth;
            }
            else if (cmd.axis_id == MOTION_AXIS_EL)
            {
              cfg.el_in_teeth  = cmd.in_teeth;
              cfg.el_out_teeth = cmd.out_teeth;
            }
            AppState_SetConfig(&cfg);
            motion_cmd_t mcmd = {
              .type         = MOTION_CMD_UPDATE_GEAR,
              .az_in_teeth  = cfg.az_in_teeth,
              .az_out_teeth = cfg.az_out_teeth,
              .el_in_teeth  = cfg.el_in_teeth,
              .el_out_teeth = cfg.el_out_teeth
            };
            (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
          }
          break;

        case SUP_CMD_SAVE_CONFIG:
        {
          /* Stop & disable motors cleanly through MotionTask before single-bank Flash erase */
          motion_cmd_t stop_cmd = { .type = MOTION_CMD_STOP };
          motion_cmd_t dis_cmd  = { .type = MOTION_CMD_SET_ENABLE, .enable = false };
          (void)xQueueSend(g_motion_cmd_queue, &stop_cmd, 0U);
          (void)xQueueSend(g_motion_cmd_queue, &dis_cmd, 0U);
          app_motion_snapshot_t msnap;
          for (uint32_t wait_i = 0U; wait_i < 10U; wait_i++)
          {
            vTaskDelay(pdMS_TO_TICKS(10U));
            AppState_GetMotionSnapshot(&msnap);
            if (!msnap.az_enabled && !msnap.el_enabled)
            {
              break;
            }
          }
          (void)BSP_FlashCfg_Save(&cfg);
          break;
        }

        case SUP_CMD_CLEAR_FAULT:
        {
          parking_in_progress = false;
          motion_cmd_t mcmd = { .type = MOTION_CMD_CLEAR_FAULT };
          (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
          sys.fault_code = 0U;
          sys.fsm = FSM_IDLE;
          break;
        }

        case SUP_CMD_ZERO_POS:
        {
          motion_cmd_t mcmd = { .type = MOTION_CMD_ZERO_POS };
          (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
          break;
        }

        case SUP_CMD_SET_ENABLE:
        {
          motion_cmd_t mcmd = {
            .type   = MOTION_CMD_SET_ENABLE,
            .enable = cmd.flag_a
          };
          (void)xQueueSend(g_motion_cmd_queue, &mcmd, 0U);
          break;
        }
      }
    }

    /* Monitor faults and GNSS site updates */
    app_motion_snapshot_t mot;
    app_gnss_snapshot_t   gnss;
    AppState_GetMotionSnapshot(&mot);
    AppState_GetGnssSnapshot(&gnss);

    if (mot.diag_fault_mask != 0U)
    {
      parking_in_progress = false;
      sys.fsm = FSM_FAULT;
      sys.fault_code = mot.diag_fault_mask;
    }
    else if ((sys.fsm == FSM_SLEWING) && mot.az_at_target && mot.el_at_target)
    {
      if (parking_in_progress)
      {
        parking_in_progress = false;
        sys.fsm = FSM_PARKED;
      }
      else
      {
        sys.fsm = FSM_TRACKING;
      }
    }

    if (gnss.pvt.pos_valid)
    {
      sys.site_lat_deg = gnss.pvt.lat_deg;
      sys.site_lon_deg = gnss.pvt.lon_deg;
      sys.site_alt_m   = gnss.pvt.alt_m;
      sys.site_valid   = true;
    }

    sys.time_valid = BSP_RTC_IsTimeValid();
    AppState_SetSystemSnapshot(&sys);
    AppState_HeartbeatKick(HB_SUPERVISOR_BIT);
  }
}
