#include "bsp/bsp_i2c.h"

#include <stdbool.h>

#include "FreeRTOS.h"
#include "i2c.h"
#include "task.h"

#define I2C_NOTIFY_DONE_BIT (1UL << 0)
#define I2C_NOTIFY_ERR_BIT  (1UL << 1)

typedef struct {
  I2C_HandleTypeDef *hi2c;
  uint8_t            idx;
} bsp_i2c_ctx_t;

static bsp_i2c_ctx_t s_ctx1 = { .hi2c = &hi2c1, .idx = 0U };
static bsp_i2c_ctx_t s_ctx2 = { .hi2c = &hi2c2, .idx = 1U };

static TaskHandle_t volatile s_wait_task[2] = { NULL, NULL };
static uint32_t volatile     s_last_err[2]  = { 0U, 0U };

static void busy_delay_us(uint32_t us)
{
  /* Rough loop at 200 MHz CPU clock (safe without DWT/SysTick) */
  volatile uint32_t count = us * 40U;
  while (count > 0U)
  {
    count--;
  }
}

static i2c_bus_status_t hal_err_to_status(uint32_t err)
{
  if ((err & HAL_I2C_ERROR_AF) != 0U)
  {
    return I2C_BUS_ERR_NACK;
  }
  if ((err & HAL_I2C_ERROR_TIMEOUT) != 0U)
  {
    return I2C_BUS_ERR_TIMEOUT;
  }
  return I2C_BUS_ERR_BUS;
}

static uint8_t hi2c_to_idx(const I2C_HandleTypeDef *hi2c)
{
  return (hi2c->Instance == I2C2) ? 1U : 0U;
}

void BSP_I2C_RecoverBus(I2C_HandleTypeDef *hi2c)
{
  if (hi2c == NULL)
  {
    return;
  }

  GPIO_TypeDef *scl_port;
  uint16_t      scl_pin;
  GPIO_TypeDef *sda_port;
  uint16_t      sda_pin;
  bool          is_i2c2 = (hi2c->Instance == I2C2);

  if (is_i2c2)
  {
    scl_port = IMU_F_I2C2_SCL_GPIO_Port;
    scl_pin  = IMU_F_I2C2_SCL_Pin;
    sda_port = IMU_F_I2C2_SDA_GPIO_Port;
    sda_pin  = IMU_F_I2C2_SDA_Pin;
  }
  else
  {
    scl_port = IMU_M_I2C1_SCL_GPIO_Port;
    scl_pin  = IMU_M_I2C1_SCL_Pin;
    sda_port = IMU_M_I2C1_SDA_GPIO_Port;
    sda_pin  = IMU_M_I2C1_SDA_Pin;
  }

  (void)HAL_I2C_DeInit(hi2c);

  GPIO_InitTypeDef gpio = {0};
  gpio.Mode  = GPIO_MODE_OUTPUT_OD;
  gpio.Pull  = GPIO_PULLUP;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;

  gpio.Pin = scl_pin;
  HAL_GPIO_Init(scl_port, &gpio);
  gpio.Pin = sda_pin;
  HAL_GPIO_Init(sda_port, &gpio);

  HAL_GPIO_WritePin(sda_port, sda_pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(scl_port, scl_pin, GPIO_PIN_SET);
  busy_delay_us(10U);

  /* Clock out up to 9 pulses to release a stuck slave holding SDA low */
  for (uint8_t i = 0U; i < 9U; i++)
  {
    HAL_GPIO_WritePin(scl_port, scl_pin, GPIO_PIN_RESET);
    busy_delay_us(10U);
    HAL_GPIO_WritePin(scl_port, scl_pin, GPIO_PIN_SET);
    busy_delay_us(10U);
  }

  /* Generate STOP condition: SDA low -> SCL high -> SDA high */
  HAL_GPIO_WritePin(sda_port, sda_pin, GPIO_PIN_RESET);
  busy_delay_us(10U);
  HAL_GPIO_WritePin(scl_port, scl_pin, GPIO_PIN_SET);
  busy_delay_us(10U);
  HAL_GPIO_WritePin(sda_port, sda_pin, GPIO_PIN_SET);
  busy_delay_us(10U);

  if (is_i2c2)
  {
    MX_I2C2_Init();
    HAL_NVIC_SetPriority(I2C2_EV_IRQn, 6U, 0U);
    HAL_NVIC_SetPriority(I2C2_ER_IRQn, 6U, 0U);
  }
  else
  {
    MX_I2C1_Init();
    HAL_NVIC_SetPriority(I2C1_EV_IRQn, 6U, 0U);
    HAL_NVIC_SetPriority(I2C1_ER_IRQn, 6U, 0U);
  }
}

static i2c_bus_status_t bsp_i2c_mem_xfer(void *ctx,
                                         bool is_write,
                                         uint8_t addr7,
                                         uint8_t reg,
                                         uint8_t *buf,
                                         size_t len,
                                         uint32_t timeout_ms)
{
  if ((ctx == NULL) || (buf == NULL) || (len == 0U))
  {
    return I2C_BUS_ERR_PARAM;
  }

  bsp_i2c_ctx_t *c = (bsp_i2c_ctx_t *)ctx;
  uint16_t addr8 = (uint16_t)((uint16_t)addr7 << 1U);

  /* Before scheduler start, use safe blocking HAL transfer */
  if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
  {
    HAL_StatusTypeDef st = is_write
        ? HAL_I2C_Mem_Write(c->hi2c, addr8, reg, I2C_MEMADD_SIZE_8BIT, buf, (uint16_t)len, timeout_ms)
        : HAL_I2C_Mem_Read(c->hi2c, addr8, reg, I2C_MEMADD_SIZE_8BIT, buf, (uint16_t)len, timeout_ms);
    if (st == HAL_OK)
    {
      return I2C_BUS_OK;
    }
    if (st == HAL_TIMEOUT)
    {
      return I2C_BUS_ERR_TIMEOUT;
    }
    return hal_err_to_status(c->hi2c->ErrorCode);
  }

  s_wait_task[c->idx] = xTaskGetCurrentTaskHandle();
  s_last_err[c->idx]  = 0U;
  (void)xTaskNotifyStateClear(NULL);

  HAL_StatusTypeDef st = is_write
      ? HAL_I2C_Mem_Write_IT(c->hi2c, addr8, reg, I2C_MEMADD_SIZE_8BIT, buf, (uint16_t)len)
      : HAL_I2C_Mem_Read_IT(c->hi2c, addr8, reg, I2C_MEMADD_SIZE_8BIT, buf, (uint16_t)len);

  if (st != HAL_OK)
  {
    s_wait_task[c->idx] = NULL;
    if (st == HAL_BUSY)
    {
      BSP_I2C_RecoverBus(c->hi2c);
    }
    return (st == HAL_TIMEOUT) ? I2C_BUS_ERR_TIMEOUT : I2C_BUS_ERR_BUS;
  }

  uint32_t bits = 0U;
  BaseType_t notified = xTaskNotifyWait(0U, UINT32_MAX, &bits, pdMS_TO_TICKS(timeout_ms));
  s_wait_task[c->idx] = NULL;

  if (notified != pdTRUE)
  {
    BSP_I2C_RecoverBus(c->hi2c);
    return I2C_BUS_ERR_TIMEOUT;
  }

  if ((bits & I2C_NOTIFY_ERR_BIT) != 0U)
  {
    i2c_bus_status_t err_st = hal_err_to_status(s_last_err[c->idx]);
    if (err_st == I2C_BUS_ERR_BUS)
    {
      BSP_I2C_RecoverBus(c->hi2c);
    }
    return err_st;
  }

  return I2C_BUS_OK;
}

static i2c_bus_status_t bsp_i2c_mem_read(void *ctx, uint8_t addr7, uint8_t reg,
                                         uint8_t *buf, size_t len, uint32_t timeout_ms)
{
  return bsp_i2c_mem_xfer(ctx, false, addr7, reg, buf, len, timeout_ms);
}

static i2c_bus_status_t bsp_i2c_mem_write(void *ctx, uint8_t addr7, uint8_t reg,
                                          const uint8_t *buf, size_t len, uint32_t timeout_ms)
{
  return bsp_i2c_mem_xfer(ctx, true, addr7, reg, (uint8_t *)buf, len, timeout_ms);
}

static void bsp_i2c_delay_ms(void *ctx, uint32_t ms)
{
  (void)ctx;
  if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
  {
    HAL_Delay(ms);
  }
  else
  {
    vTaskDelay(pdMS_TO_TICKS(ms));
  }
}

static const i2c_bus_t s_bus1 = {
  .ctx       = &s_ctx1,
  .mem_read  = bsp_i2c_mem_read,
  .mem_write = bsp_i2c_mem_write,
  .delay_ms  = bsp_i2c_delay_ms
};

static const i2c_bus_t s_bus2 = {
  .ctx       = &s_ctx2,
  .mem_read  = bsp_i2c_mem_read,
  .mem_write = bsp_i2c_mem_write,
  .delay_ms  = bsp_i2c_delay_ms
};

const i2c_bus_t *BSP_I2C_GetBus1(void)
{
  return &s_bus1;
}

const i2c_bus_t *BSP_I2C_GetBus2(void)
{
  return &s_bus2;
}

void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
  uint8_t idx = hi2c_to_idx(hi2c);
  TaskHandle_t task = s_wait_task[idx];
  if (task != NULL)
  {
    BaseType_t hpw = pdFALSE;
    (void)xTaskNotifyFromISR(task, I2C_NOTIFY_DONE_BIT, eSetBits, &hpw);
    portYIELD_FROM_ISR(hpw);
  }
}

void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
  uint8_t idx = hi2c_to_idx(hi2c);
  TaskHandle_t task = s_wait_task[idx];
  if (task != NULL)
  {
    BaseType_t hpw = pdFALSE;
    (void)xTaskNotifyFromISR(task, I2C_NOTIFY_DONE_BIT, eSetBits, &hpw);
    portYIELD_FROM_ISR(hpw);
  }
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
  uint8_t idx = hi2c_to_idx(hi2c);
  s_last_err[idx] = hi2c->ErrorCode;
  TaskHandle_t task = s_wait_task[idx];
  if (task != NULL)
  {
    BaseType_t hpw = pdFALSE;
    (void)xTaskNotifyFromISR(task, I2C_NOTIFY_ERR_BIT, eSetBits, &hpw);
    portYIELD_FROM_ISR(hpw);
  }
}
