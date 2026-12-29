#ifndef BSP_RTC_H
#define BSP_RTC_H

#include <stdbool.h>
#include <stdint.h>

#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  uint16_t year;   /* Full year, e.g. 2026 */
  uint8_t  month;  /* 1..12 */
  uint8_t  day;    /* 1..31 */
  uint8_t  hour;   /* 0..23 */
  uint8_t  minute; /* 0..59 */
  uint8_t  second; /* 0..59 */
} bsp_utc_time_t;

/**
 * @brief Returns false after every cold boot (VBAT = +3.3V, no backup cell)
 *        until synchronized via GNSS or ESP32 time_sync.
 */
bool BSP_RTC_IsTimeValid(void);

HAL_StatusTypeDef BSP_RTC_SetUtc(const bsp_utc_time_t *utc);
bool BSP_RTC_GetUtc(bsp_utc_time_t *out);

#ifdef __cplusplus
}
#endif

#endif /* BSP_RTC_H */
