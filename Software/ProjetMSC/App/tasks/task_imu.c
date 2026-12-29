#include "tasks/task_imu.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "FreeRTOS.h"
#include "bsp/bsp_i2c.h"
#include "drivers/bno055.h"
#include "drivers/mcp23008.h"
#include "task.h"
#include "tasks/app_state.h"

#define IMU_PERIOD_MS        20U   /* 50 Hz */
#define IMU_CAL_PERIOD_TICKS 25U   /* 500 ms */
#define IMU_RETRY_TICKS      100U  /* 2 s */

static bno055_dev_t   s_imu_m;
static bno055_dev_t   s_imu_f;
static mcp23008_dev_t s_mcp;

static void try_init_sensors(app_imu_snapshot_t *snap, const app_config_t *cfg)
{
  const i2c_bus_t *bus1 = BSP_I2C_GetBus1();
  const i2c_bus_t *bus2 = BSP_I2C_GetBus2();

  if (cfg->imu_m_enabled && !snap->imu_m_ok)
  {
    if (bno055_init(&s_imu_m, bus1, BNO055_I2C_ADDR_HIGH, BNO055_MODE_NDOF, true) == BNO055_OK)
    {
      if (cfg->bno_m_offsets_valid)
      {
        (void)bno055_write_offsets(&s_imu_m, cfg->bno_m_offsets);
      }
      snap->imu_m_ok = true;
    }
  }
  else if (!cfg->imu_m_enabled)
  {
    snap->imu_m_ok = false;
  }

  /* MCP23008 on PCB_Fils: turns +3V3 ENN / +5V ENN OFF on init */
  if (!snap->mcp_present)
  {
    if (mcp23008_init(&s_mcp, bus2, MCP23008_I2C_ADDR_DEFAULT) == MCP23008_OK)
    {
      snap->mcp_present = true;
      snap->tip_3v3_on  = false;
      snap->tip_5v_on   = false;
    }
  }

  if (cfg->imu_f_enabled && !snap->imu_f_ok)
  {
    if (bno055_init(&s_imu_f, bus2, BNO055_I2C_ADDR_HIGH, BNO055_MODE_NDOF, true) == BNO055_OK)
    {
      if (cfg->bno_f_offsets_valid)
      {
        (void)bno055_write_offsets(&s_imu_f, cfg->bno_f_offsets);
      }
      snap->imu_f_ok = true;
    }
  }
  else if (!cfg->imu_f_enabled)
  {
    snap->imu_f_ok = false;
  }
}

void TaskImu_Run(void *arg)
{
  (void)arg;

  app_imu_snapshot_t snap;
  memset(&snap, 0, sizeof(snap));
  snap.q_m.w = 1.0;
  snap.q_f.w = 1.0;

  app_config_t cfg;
  AppState_GetConfig(&cfg);
  try_init_sensors(&snap, &cfg);
  AppState_SetImuSnapshot(&snap);

  TickType_t last_wake = xTaskGetTickCount();
  uint32_t loop_cnt = 0U;

  for (;;)
  {
    loop_cnt++;
    AppState_GetConfig(&cfg);

    /* Process queued commands */
    imu_cmd_t cmd;
    while (xQueueReceive(g_imu_cmd_queue, &cmd, 0U) == pdTRUE)
    {
      switch (cmd.type)
      {
        case IMU_CMD_SET_TIP_POWER:
          if (snap.mcp_present &&
              (mcp23008_set_tip_power(&s_mcp, cmd.en_3v3, cmd.en_5v) == MCP23008_OK))
          {
            snap.tip_3v3_on = cmd.en_3v3;
            snap.tip_5v_on  = cmd.en_5v;
          }
          else if (!s_mcp.present)
          {
            snap.mcp_present = false;
          }
          break;

        case IMU_CMD_REINIT:
          snap.imu_m_ok = false;
          snap.imu_f_ok = false;
          snap.mcp_present = false;
          try_init_sensors(&snap, &cfg);
          break;

        case IMU_CMD_CAPTURE_OFFSETS:
          if (snap.imu_m_ok &&
              (bno055_read_offsets(&s_imu_m, cfg.bno_m_offsets) == BNO055_OK))
          {
            cfg.bno_m_offsets_valid = true;
          }
          if (snap.imu_f_ok &&
              (bno055_read_offsets(&s_imu_f, cfg.bno_f_offsets) == BNO055_OK))
          {
            cfg.bno_f_offsets_valid = true;
          }
          AppState_SetConfig(&cfg);
          break;
      }
    }

    /* Periodic retry for absent enabled sensors */
    if ((loop_cnt % IMU_RETRY_TICKS) == 0U)
    {
      try_init_sensors(&snap, &cfg);
    }

    /* Read quaternions */
    if (cfg.imu_m_enabled && snap.imu_m_ok)
    {
      bno055_quat_t q;
      bno055_status_t st = bno055_read_quaternion(&s_imu_m, &q);
      if (st == BNO055_OK)
      {
        snap.q_m.w = q.w;
        snap.q_m.x = q.x;
        snap.q_m.y = q.y;
        snap.q_m.z = q.z;
      }
      else if (st == BNO055_ERR_BUS)
      {
        snap.imu_m_ok = false;
      }
    }

    if (cfg.imu_f_enabled && snap.imu_f_ok)
    {
      bno055_quat_t q;
      bno055_status_t st = bno055_read_quaternion(&s_imu_f, &q);
      if (st == BNO055_OK)
      {
        snap.q_f.w = q.w;
        snap.q_f.x = q.x;
        snap.q_f.y = q.y;
        snap.q_f.z = q.z;
      }
      else if (st == BNO055_ERR_BUS)
      {
        snap.imu_f_ok = false;
      }
    }

    /* Read calibration status every 500 ms */
    if ((loop_cnt % IMU_CAL_PERIOD_TICKS) == 0U)
    {
      if (cfg.imu_m_enabled && snap.imu_m_ok)
      {
        (void)bno055_read_calib_status(&s_imu_m, &snap.cal_m);
      }
      if (cfg.imu_f_enabled && snap.imu_f_ok)
      {
        (void)bno055_read_calib_status(&s_imu_f, &snap.cal_f);
      }
    }

    snap.update_tick = xTaskGetTickCount();
    AppState_SetImuSnapshot(&snap);
    AppState_HeartbeatKick(HB_IMU_BIT);

    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(IMU_PERIOD_MS));
  }
}
