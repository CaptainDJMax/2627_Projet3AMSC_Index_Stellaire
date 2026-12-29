#include "tasks/app_state.h"

#include <string.h>

#include "task.h"

#define MOTION_QUEUE_LEN 8U
#define SUP_QUEUE_LEN    12U
#define IMU_QUEUE_LEN    6U

QueueHandle_t g_motion_cmd_queue = NULL;
QueueHandle_t g_sup_cmd_queue    = NULL;
QueueHandle_t g_imu_cmd_queue    = NULL;

static StaticQueue_t s_motion_q_ctrl;
static uint8_t       s_motion_q_buf[MOTION_QUEUE_LEN * sizeof(motion_cmd_t)];

static StaticQueue_t s_sup_q_ctrl;
static uint8_t       s_sup_q_buf[SUP_QUEUE_LEN * sizeof(sup_cmd_t)];

static StaticQueue_t s_imu_q_ctrl;
static uint8_t       s_imu_q_buf[IMU_QUEUE_LEN * sizeof(imu_cmd_t)];

static app_config_t          s_config;
static app_imu_snapshot_t    s_imu_snap;
static app_gnss_snapshot_t   s_gnss_snap;
static app_motion_snapshot_t s_motion_snap;
static app_system_snapshot_t s_sys_snap;
static volatile uint32_t     s_hb_mask = 0U;

void AppState_ConfigSetDefaults(app_config_t *cfg)
{
  if (cfg == NULL)
  {
    return;
  }
  memset(cfg, 0, sizeof(*cfg));
  cfg->magic   = APP_CONFIG_MAGIC;
  cfg->version = APP_CONFIG_VERSION;

  cfg->imu_m_enabled = true;
  cfg->imu_f_enabled = false; /* Arm not assembled yet */
  cfg->gnss_enabled  = true;

  cfg->az_in_teeth  = MECH_DEFAULT_INPUT_TEETH;
  cfg->az_out_teeth = MECH_DEFAULT_OUTPUT_TEETH;
  cfg->el_in_teeth  = MECH_DEFAULT_INPUT_TEETH;
  cfg->el_out_teeth = MECH_DEFAULT_OUTPUT_TEETH;

  cfg->pid_az.kp             = 2.0;
  cfg->pid_az.ki             = 0.2;
  cfg->pid_az.kd             = 0.05;
  cfg->pid_az.deadband_deg   = 0.7;
  cfg->pid_az.max_vel_deg_s  = 15.0;
  cfg->pid_az.integral_limit = 5.0;
  cfg->pid_az.d_filter_alpha = 0.3;

  cfg->pid_el = cfg->pid_az;

  cfg->park_az_deg = 0.0;
  cfg->park_el_deg = 0.0;
}

void AppState_Init(void)
{
  AppState_ConfigSetDefaults(&s_config);
  memset(&s_imu_snap, 0, sizeof(s_imu_snap));
  s_imu_snap.q_m.w = 1.0;
  s_imu_snap.q_f.w = 1.0;
  memset(&s_gnss_snap, 0, sizeof(s_gnss_snap));
  memset(&s_motion_snap, 0, sizeof(s_motion_snap));
  memset(&s_sys_snap, 0, sizeof(s_sys_snap));
  s_sys_snap.fsm = FSM_BOOT;
  s_hb_mask = 0U;

  g_motion_cmd_queue = xQueueCreateStatic(MOTION_QUEUE_LEN, sizeof(motion_cmd_t),
                                          s_motion_q_buf, &s_motion_q_ctrl);
  g_sup_cmd_queue    = xQueueCreateStatic(SUP_QUEUE_LEN, sizeof(sup_cmd_t),
                                          s_sup_q_buf, &s_sup_q_ctrl);
  g_imu_cmd_queue    = xQueueCreateStatic(IMU_QUEUE_LEN, sizeof(imu_cmd_t),
                                          s_imu_q_buf, &s_imu_q_ctrl);
}

void AppState_GetConfig(app_config_t *out)
{
  if (out == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  *out = s_config;
  taskEXIT_CRITICAL();
}

void AppState_SetConfig(const app_config_t *cfg)
{
  if (cfg == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  s_config = *cfg;
  taskEXIT_CRITICAL();
}

void AppState_SetImuSnapshot(const app_imu_snapshot_t *snap)
{
  if (snap == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  s_imu_snap = *snap;
  taskEXIT_CRITICAL();
}

void AppState_GetImuSnapshot(app_imu_snapshot_t *out)
{
  if (out == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  *out = s_imu_snap;
  taskEXIT_CRITICAL();
}

void AppState_SetGnssSnapshot(const app_gnss_snapshot_t *snap)
{
  if (snap == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  s_gnss_snap = *snap;
  taskEXIT_CRITICAL();
}

void AppState_GetGnssSnapshot(app_gnss_snapshot_t *out)
{
  if (out == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  *out = s_gnss_snap;
  taskEXIT_CRITICAL();
}

void AppState_SetMotionSnapshot(const app_motion_snapshot_t *snap)
{
  if (snap == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  s_motion_snap = *snap;
  taskEXIT_CRITICAL();
}

void AppState_GetMotionSnapshot(app_motion_snapshot_t *out)
{
  if (out == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  *out = s_motion_snap;
  taskEXIT_CRITICAL();
}

void AppState_SetSystemSnapshot(const app_system_snapshot_t *snap)
{
  if (snap == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  s_sys_snap = *snap;
  taskEXIT_CRITICAL();
}

void AppState_GetSystemSnapshot(app_system_snapshot_t *out)
{
  if (out == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  *out = s_sys_snap;
  taskEXIT_CRITICAL();
}

void AppState_HeartbeatKick(uint32_t bit)
{
  taskENTER_CRITICAL();
  s_hb_mask |= bit;
  taskEXIT_CRITICAL();
}

uint32_t AppState_HeartbeatTakeAll(void)
{
  uint32_t val;
  taskENTER_CRITICAL();
  val = s_hb_mask;
  if ((val & HB_ALL_CRITICAL) == HB_ALL_CRITICAL)
  {
    s_hb_mask = 0U;
  }
  taskEXIT_CRITICAL();
  return val;
}
