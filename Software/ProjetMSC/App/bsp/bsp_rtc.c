#include "bsp/bsp_rtc.h"

#include "rtc.h"

static volatile bool s_time_valid = false;

bool BSP_RTC_IsTimeValid(void)
{
  return s_time_valid;
}

HAL_StatusTypeDef BSP_RTC_SetUtc(const bsp_utc_time_t *utc)
{
  if ((utc == NULL) || (utc->year < 2000U) || (utc->year > 2099U) ||
      (utc->month < 1U) || (utc->month > 12U) ||
      (utc->day < 1U) || (utc->day > 31U) ||
      (utc->hour > 23U) || (utc->minute > 59U) || (utc->second > 59U))
  {
    return HAL_ERROR;
  }

  RTC_TimeTypeDef t = {0};
  RTC_DateTypeDef d = {0};

  t.Hours          = utc->hour;
  t.Minutes        = utc->minute;
  t.Seconds        = utc->second;
  t.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
  t.StoreOperation = RTC_STOREOPERATION_RESET;

  d.WeekDay = RTC_WEEKDAY_MONDAY;
  d.Month   = utc->month;
  d.Date    = utc->day;
  d.Year    = (uint8_t)(utc->year - 2000U);

  HAL_StatusTypeDef st = HAL_RTC_SetTime(&hrtc, &t, RTC_FORMAT_BIN);
  if (st != HAL_OK)
  {
    return st;
  }
  st = HAL_RTC_SetDate(&hrtc, &d, RTC_FORMAT_BIN);
  if (st != HAL_OK)
  {
    return st;
  }

  s_time_valid = true;
  return HAL_OK;
}

bool BSP_RTC_GetUtc(bsp_utc_time_t *out)
{
  if (out == NULL)
  {
    return false;
  }

  RTC_TimeTypeDef t = {0};
  RTC_DateTypeDef d = {0};

  /* Always read Time THEN Date to unlock STM32 RTC shadow registers */
  if (HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN) != HAL_OK)
  {
    return false;
  }
  if (HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN) != HAL_OK)
  {
    return false;
  }

  out->year   = (uint16_t)(2000U + d.Year);
  out->month  = d.Month;
  out->day    = d.Date;
  out->hour   = t.Hours;
  out->minute = t.Minutes;
  out->second = t.Seconds;
  return s_time_valid;
}
