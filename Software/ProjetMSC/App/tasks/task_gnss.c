#include "tasks/task_gnss.h"

#include <stdint.h>

#include "FreeRTOS.h"
#include "bsp/bsp_uart_dma.h"
#include "drivers/gnss_nmea.h"
#include "task.h"
#include "tasks/app_state.h"

#define GNSS_RTC_RESYNC_MS 60000U

static gnss_nmea_parser_t s_parser;

void TaskGnss_Run(void *arg)
{
  (void)arg;

  gnss_nmea_init(&s_parser);
  (void)BSP_UartDma_StartUart5Rx(xTaskGetCurrentTaskHandle());

  TickType_t last_rtc_sync = 0U;
  bool       rtc_synced_once = false;
  uint8_t    chunk[128];
  app_gnss_snapshot_t snap = {0};

  for (;;)
  {
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(200U));

    app_config_t cfg;
    AppState_GetConfig(&cfg);

    size_t n = BSP_UartDma_ReadUart5(chunk, sizeof(chunk));
    if (cfg.gnss_enabled && (n > 0U))
    {
      if (gnss_nmea_feed_buffer(&s_parser, chunk, n) > 0U)
      {
        gnss_nmea_get_pvt(&s_parser, &snap.pvt);
        snap.valid_sentences = s_parser.valid_sentences;
        snap.checksum_errors = s_parser.checksum_errors;
        snap.update_tick     = xTaskGetTickCount();
        AppState_SetGnssSnapshot(&snap);

        if (snap.pvt.pos_valid && snap.pvt.time_valid && snap.pvt.date_valid)
        {
          TickType_t now = xTaskGetTickCount();
          if (!rtc_synced_once || ((now - last_rtc_sync) >= pdMS_TO_TICKS(GNSS_RTC_RESYNC_MS)))
          {
            sup_cmd_t cmd = {
              .type = SUP_CMD_TIME_SYNC,
              .utc = {
                .year   = snap.pvt.year,
                .month  = snap.pvt.month,
                .day    = snap.pvt.day,
                .hour   = snap.pvt.hour,
                .minute = snap.pvt.minute,
                .second = snap.pvt.second
              },
              .lat_deg      = snap.pvt.lat_deg,
              .lon_deg      = snap.pvt.lon_deg,
              .alt_m        = snap.pvt.alt_m,
              .pos_provided = true
            };
            if (xQueueSend(g_sup_cmd_queue, &cmd, 0U) == pdTRUE)
            {
              rtc_synced_once = true;
              last_rtc_sync = now;
            }
          }
        }
      }
    }

    AppState_HeartbeatKick(HB_GNSS_BIT);
  }
}
