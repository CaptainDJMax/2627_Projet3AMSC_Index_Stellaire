#include "tasks/task_com_esp32.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "bsp/bsp_uart_dma.h"
#include "task.h"
#include "tasks/app_state.h"

#define ESP32_LINE_MAX      512U
#define ESP32_TELEM_PERIOD  1000U

static char   s_rx_line[ESP32_LINE_MAX];
static size_t s_rx_len = 0U;

static const char *fsm_name(app_fsm_state_t fsm)
{
  switch (fsm)
  {
    case FSM_BOOT:        return "BOOT";
    case FSM_IDLE:        return "IDLE";
    case FSM_CALIBRATING: return "CALIBRATING";
    case FSM_SLEWING:     return "SLEWING";
    case FSM_TRACKING:    return "TRACKING";
    case FSM_PARKED:      return "PARKED";
    case FSM_FAULT:       return "FAULT";
    default:              return "UNKNOWN";
  }
}

static size_t append_xor_checksum(char *buf, size_t max_len)
{
  size_t len = strlen(buf);
  if ((len + 5U) >= max_len)
  {
    return 0U;
  }
  uint8_t x = 0U;
  for (size_t i = 0U; i < len; i++)
  {
    x ^= (uint8_t)buf[i];
  }
  int n = snprintf(buf + len, max_len - len, "*%02X\n", x);
  return (n > 0) ? (len + (size_t)n) : 0U;
}

static void send_telemetry_1hz(void)
{
  app_system_snapshot_t sys;
  app_motion_snapshot_t mot;
  app_imu_snapshot_t    imu;
  app_gnss_snapshot_t   gnss;

  AppState_GetSystemSnapshot(&sys);
  AppState_GetMotionSnapshot(&mot);
  AppState_GetImuSnapshot(&imu);
  AppState_GetGnssSnapshot(&gnss);

  int32_t az_c = (int32_t)(mot.az_deg * 100.0);
  int32_t el_c = (int32_t)(mot.el_deg * 100.0);
  int32_t taz_c = (int32_t)(mot.target_az_deg * 100.0);
  int32_t tel_c = (int32_t)(mot.target_el_deg * 100.0);

  char line[256];
  (void)snprintf(
      line, sizeof(line),
      "{\"t\":\"telemetry\",\"fsm\":\"%s\",\"mode\":\"%s\","
      "\"az\":%ld.%02ld,\"el\":%s%ld.%02ld,"
      "\"taz\":%ld.%02ld,\"tel\":%s%ld.%02ld,"
      "\"rtc\":%s,\"gnss\":%s,\"imu_m\":%s,\"imu_f\":%s,"
      "\"tmc_az\":\"%s\",\"tmc_el\":\"%s\",\"fault\":%lu}",
      fsm_name(sys.fsm),
      (mot.ctrl_mode == CTRL_MODE_BNO_PID) ? "pid" : "step",
      (long)(az_c / 100), (long)labs(az_c % 100),
      (el_c < 0) ? "-" : "", (long)labs(el_c / 100), (long)labs(el_c % 100),
      (long)(taz_c / 100), (long)labs(taz_c % 100),
      (tel_c < 0) ? "-" : "", (long)labs(tel_c / 100), (long)labs(tel_c % 100),
      sys.time_valid ? "true" : "false",
      gnss.pvt.pos_valid ? "true" : "false",
      imu.imu_m_ok ? "true" : "false",
      imu.imu_f_ok ? "true" : "false",
      mot.tmc_az_ok ? "OK" : "OFF",
      mot.tmc_el_ok ? "OK" : "OFF",
      (unsigned long)sys.fault_code);

  size_t total = append_xor_checksum(line, sizeof(line));
  if (total > 0U)
  {
    (void)BSP_UartDma_SendUart7((const uint8_t *)line, total, 50U);
  }
}

void TaskComEsp32_Run(void *arg)
{
  (void)arg;

  (void)BSP_UartDma_StartUart7Rx(xTaskGetCurrentTaskHandle());

  TickType_t last_telem = xTaskGetTickCount();
  uint8_t chunk[128];

  for (;;)
  {
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100U));

    size_t n = BSP_UartDma_ReadUart7(chunk, sizeof(chunk));
    for (size_t i = 0U; i < n; i++)
    {
      char c = (char)chunk[i];
      if ((c == '\r') || (c == '\n'))
      {
        /* Ready to dispatch complete NDJSON line to App/proto/ parser */
        s_rx_len = 0U;
      }
      else if (s_rx_len < (ESP32_LINE_MAX - 1U))
      {
        s_rx_line[s_rx_len++] = c;
      }
      else
      {
        s_rx_len = 0U;
      }
    }

    TickType_t now = xTaskGetTickCount();
    if ((now - last_telem) >= pdMS_TO_TICKS(ESP32_TELEM_PERIOD))
    {
      last_telem = now;
      send_telemetry_1hz();
    }

    AppState_HeartbeatKick(HB_COM_ESP32_BIT);
  }
}
