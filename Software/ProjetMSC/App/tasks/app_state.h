#ifndef APP_STATE_H
#define APP_STATE_H

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "bsp/bsp_rtc.h"
#include "drivers/bno055.h"
#include "drivers/gnss_nmea.h"
#include "drivers/tmc2209.h"
#include "motion/kinematics.h"
#include "motion/mech_config.h"
#include "motion/motion_pid.h"
#include "queue.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Heartbeat bits for supervised critical tasks */
#define HB_MOTION_BIT     (1U << 0)
#define HB_IMU_BIT        (1U << 1)
#define HB_COM_ESP32_BIT  (1U << 2)
#define HB_GNSS_BIT       (1U << 3)
#define HB_SUPERVISOR_BIT (1U << 4)
#define HB_ALL_CRITICAL   (HB_MOTION_BIT | HB_IMU_BIT | HB_COM_ESP32_BIT | \
                           HB_GNSS_BIT | HB_SUPERVISOR_BIT)

#define APP_CONFIG_MAGIC   0x5354454CUL /* "STEL" */
#define APP_CONFIG_VERSION 1U

typedef enum {
  CTRL_MODE_STEP_TRACKING = 0,
  CTRL_MODE_BNO_PID
} ctrl_mode_t;

typedef enum {
  TMC_CHOP_AUTO = 0,
  TMC_CHOP_SILENT,
  TMC_CHOP_SPREAD
} tmc_chopper_mode_t;

typedef enum {
  FSM_BOOT = 0,
  FSM_IDLE,
  FSM_CALIBRATING,
  FSM_SLEWING,
  FSM_TRACKING,
  FSM_PARKED,
  FSM_FAULT
} app_fsm_state_t;

/* Persisted configuration stored in Flash Bank 1 Sector 7 (0x080E0000) */
typedef struct __attribute__((aligned(32))) {
  uint32_t magic;
  uint32_t version;

  bool     imu_m_enabled;
  bool     imu_f_enabled;
  bool     gnss_enabled;
  uint8_t  reserved0;

  uint16_t az_in_teeth;
  uint16_t az_out_teeth;
  uint16_t el_in_teeth;
  uint16_t el_out_teeth;

  double   last_lat_deg;
  double   last_lon_deg;
  double   last_alt_m;
  bool     last_pos_valid;

  uint8_t  bno_m_offsets[BNO055_OFFSETS_LEN];
  bool     bno_m_offsets_valid;
  uint8_t  bno_f_offsets[BNO055_OFFSETS_LEN];
  bool     bno_f_offsets_valid;

  motion_pid_cfg_t pid_az;
  motion_pid_cfg_t pid_el;

  double   park_az_deg;
  double   park_el_deg;

  uint32_t crc32;
} app_config_t;

typedef struct {
  motion_quat_t  q_m;
  bno055_calib_t cal_m;
  bool           imu_m_ok;

  motion_quat_t  q_f;
  bno055_calib_t cal_f;
  bool           imu_f_ok;

  bool           mcp_present;
  bool           tip_3v3_on;
  bool           tip_5v_on;
  uint32_t       update_tick;
} app_imu_snapshot_t;

typedef struct {
  gnss_pvt_t pvt;
  uint32_t   valid_sentences;
  uint32_t   checksum_errors;
  uint32_t   update_tick;
} app_gnss_snapshot_t;

typedef struct {
  double         az_deg;
  double         el_deg;
  int64_t        az_u256;
  int64_t        el_u256;
  double         target_az_deg;
  double         target_el_deg;
  uint16_t       az_microsteps;
  uint16_t       el_microsteps;
  bool           az_enabled;
  bool           el_enabled;
  bool           az_at_target;
  bool           el_at_target;
  ctrl_mode_t        ctrl_mode;
  tmc_chopper_mode_t chopper_mode;
  bool               tmc_az_ok;
  bool            tmc_el_ok;
  tmc2209_status_t tmc_az_err;
  tmc2209_status_t tmc_el_err;
  tmc2209_diag_t  diag_az;
  tmc2209_diag_t diag_el;
  uint32_t       diag_fault_mask;
  uint32_t       update_tick;
} app_motion_snapshot_t;

typedef struct {
  app_fsm_state_t fsm;
  ctrl_mode_t     ctrl_mode;
  bool            time_valid;
  bool            site_valid;
  double          site_lat_deg;
  double          site_lon_deg;
  double          site_alt_m;
  uint32_t        fault_code;
} app_system_snapshot_t;

/* Queued commands */
typedef enum {
  MOTION_CMD_GOTO_AZALT = 0,
  MOTION_CMD_MOVE_REL,
  MOTION_CMD_STOP,
  MOTION_CMD_SET_MODE,
  MOTION_CMD_SET_CHOPPER,
  MOTION_CMD_SET_BASE_QUAT,
  MOTION_CMD_ZERO_POS,
  MOTION_CMD_SET_ENABLE,
  MOTION_CMD_UPDATE_GEAR,
  MOTION_CMD_CLEAR_FAULT
} motion_cmd_type_t;

typedef struct {
  motion_cmd_type_t  type;
  double             az_deg;
  double             el_deg;
  ctrl_mode_t        mode;
  bool               set_chopper;
  tmc_chopper_mode_t chopper_mode;
  motion_quat_t      q_base;
  bool               enable;
  uint16_t           az_in_teeth;
  uint16_t           az_out_teeth;
  uint16_t           el_in_teeth;
  uint16_t           el_out_teeth;
} motion_cmd_t;

typedef enum {
  IMU_CMD_SET_TIP_POWER = 0,
  IMU_CMD_REINIT,
  IMU_CMD_CAPTURE_OFFSETS
} imu_cmd_type_t;

typedef struct {
  imu_cmd_type_t type;
  bool           en_3v3;
  bool           en_5v;
} imu_cmd_t;

typedef enum {
  SUP_CMD_GOTO_AZALT = 0,
  SUP_CMD_MOVE_REL,
  SUP_CMD_PARK,
  SUP_CMD_STOP,
  SUP_CMD_CALIBRATE,
  SUP_CMD_SET_MODE,
  SUP_CMD_SET_CHOPPER,
  SUP_CMD_TIP_POWER,
  SUP_CMD_TIME_SYNC,
  SUP_CMD_SET_SENSOR_CFG,
  SUP_CMD_SET_GEAR,
  SUP_CMD_SAVE_CONFIG,
  SUP_CMD_CLEAR_FAULT,
  SUP_CMD_ZERO_POS,
  SUP_CMD_SET_ENABLE
} sup_cmd_type_t;

typedef enum {
  SENSOR_IMU_M = 0,
  SENSOR_IMU_F,
  SENSOR_GNSS
} sensor_id_t;

typedef struct {
  sup_cmd_type_t type;
  double         az_deg;
  double         el_deg;
  ctrl_mode_t        mode;
  bool               set_chopper;
  tmc_chopper_mode_t chopper_mode;
  bool               flag_a;
  bool           flag_b;
  bsp_utc_time_t utc;
  double         lat_deg;
  double         lon_deg;
  double         alt_m;
  bool           pos_provided;
  sensor_id_t    sensor_id;
  motion_axis_id_t axis_id;
  uint16_t       in_teeth;
  uint16_t       out_teeth;
} sup_cmd_t;

extern QueueHandle_t g_motion_cmd_queue;
extern QueueHandle_t g_sup_cmd_queue;
extern QueueHandle_t g_imu_cmd_queue;

void AppState_Init(void);
void AppState_ConfigSetDefaults(app_config_t *cfg);
void AppState_GetConfig(app_config_t *out);
void AppState_SetConfig(const app_config_t *cfg);

void AppState_SetImuSnapshot(const app_imu_snapshot_t *snap);
void AppState_GetImuSnapshot(app_imu_snapshot_t *out);

void AppState_SetGnssSnapshot(const app_gnss_snapshot_t *snap);
void AppState_GetGnssSnapshot(app_gnss_snapshot_t *out);

void AppState_SetMotionSnapshot(const app_motion_snapshot_t *snap);
void AppState_GetMotionSnapshot(app_motion_snapshot_t *out);

void AppState_SetSystemSnapshot(const app_system_snapshot_t *snap);
void AppState_GetSystemSnapshot(app_system_snapshot_t *out);

void AppState_HeartbeatKick(uint32_t bit);
uint32_t AppState_HeartbeatTakeAll(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_STATE_H */
