#include "app_main.h"

#include <stdint.h>

#include "FreeRTOS.h"
#include "bsp/bsp_flash_cfg.h"
#include "bsp/bsp_mpu.h"
#include "bsp/bsp_safety.h"
#include "bsp/bsp_tim7.h"
#include "bsp/bsp_uart_dma.h"
#include "main.h"
#include "task.h"
#include "tasks/app_state.h"
#include "tasks/task_com_esp32.h"
#include "tasks/task_diag_log.h"
#include "tasks/task_gnss.h"
#include "tasks/task_imu.h"
#include "tasks/task_motion.h"
#include "tasks/task_supervisor.h"

/* Task priorities (architecture spec: Motion 5 > Imu 4 > Com/Gnss 3 > Sup 2 > Diag 1) */
#define PRIO_MOTION       (5U)
#define PRIO_IMU          (4U)
#define PRIO_COM_ESP32    (3U)
#define PRIO_GNSS         (3U)
#define PRIO_SUPERVISOR   (2U)
#define PRIO_DIAG_LOG     (1U)

/* Stack sizes in 32-bit words (total = 4096 words = 16 KB) */
#define STACK_MOTION      (768U)
#define STACK_IMU         (512U)
#define STACK_COM_ESP32   (768U)
#define STACK_GNSS        (512U)
#define STACK_SUPERVISOR  (768U)
#define STACK_DIAG_LOG    (768U)

/* Static task control blocks and stacks (zero runtime malloc) */
static StaticTask_t s_motion_tcb;
static StackType_t  s_motion_stack[STACK_MOTION];

static StaticTask_t s_imu_tcb;
static StackType_t  s_imu_stack[STACK_IMU];

static StaticTask_t s_com_esp32_tcb;
static StackType_t  s_com_esp32_stack[STACK_COM_ESP32];

static StaticTask_t s_gnss_tcb;
static StackType_t  s_gnss_stack[STACK_GNSS];

static StaticTask_t s_supervisor_tcb;
static StackType_t  s_supervisor_stack[STACK_SUPERVISOR];

static StaticTask_t s_diag_log_tcb;
static StackType_t  s_diag_log_stack[STACK_DIAG_LOG];

static void configure_nvic_priorities(void)
{
  /* Priority 5: real-time motor control */
  HAL_NVIC_SetPriority(TIM1_UP_IRQn, 5U, 0U);
  HAL_NVIC_SetPriority(TIM8_UP_TIM13_IRQn, 5U, 0U);

  /* Priority 6: ESP32 RX + I2C IMU buses */
  HAL_NVIC_SetPriority(UART7_IRQn, 6U, 0U);
  HAL_NVIC_SetPriority(DMA1_Stream1_IRQn, 6U, 0U);
  HAL_NVIC_SetPriority(I2C1_EV_IRQn, 6U, 0U);
  HAL_NVIC_SetPriority(I2C1_ER_IRQn, 6U, 0U);
  HAL_NVIC_SetPriority(I2C2_EV_IRQn, 6U, 0U);
  HAL_NVIC_SetPriority(I2C2_ER_IRQn, 6U, 0U);

  /* Priority 7: GNSS RX + ESP32 TX */
  HAL_NVIC_SetPriority(UART5_IRQn, 7U, 0U);
  HAL_NVIC_SetPriority(DMA1_Stream0_IRQn, 7U, 0U);
  HAL_NVIC_SetPriority(DMA1_Stream2_IRQn, 7U, 0U);

  /* Priority 8: Debug console / CLI */
  HAL_NVIC_SetPriority(UART9_IRQn, 8U, 0U);
  HAL_NVIC_SetPriority(DMA1_Stream3_IRQn, 8U, 0U);
}

void App_Init(void)
{
  /* Guarantee motor outputs disabled before starting RTOS */
  BSP_EmergencyMotorCutoff();

  /* Configure RAM_D2 (0x30000000, 32 KB) non-cacheable for DMA buffers */
  BSP_MPU_ConfigRamD2();

  /* Apply NVIC hierarchy from docs/firmware-architecture.md */
  configure_nvic_priorities();

  /* Initialize shared state queues and load persisted config (or GT2 20/60 defaults) */
  AppState_Init();
  app_config_t cfg;
  (void)BSP_FlashCfg_Load(&cfg);
  AppState_SetConfig(&cfg);

  /* Initialize static UART TX completion semaphores */
  BSP_UartDma_Init();

  /* Start 1 kHz motion/safety tick on TIM7 */
  if (BSP_TIM7_Init() != HAL_OK)
  {
    Error_Handler();
  }
}

void App_Start(void)
{
  (void)xTaskCreateStatic(TaskMotion_Run, "MotionTask", STACK_MOTION, NULL,
                          PRIO_MOTION, s_motion_stack, &s_motion_tcb);
  (void)xTaskCreateStatic(TaskImu_Run, "ImuTask", STACK_IMU, NULL,
                          PRIO_IMU, s_imu_stack, &s_imu_tcb);
  (void)xTaskCreateStatic(TaskComEsp32_Run, "ComEsp32Task", STACK_COM_ESP32, NULL,
                          PRIO_COM_ESP32, s_com_esp32_stack, &s_com_esp32_tcb);
  (void)xTaskCreateStatic(TaskGnss_Run, "GnssTask", STACK_GNSS, NULL,
                          PRIO_GNSS, s_gnss_stack, &s_gnss_tcb);
  (void)xTaskCreateStatic(TaskSupervisor_Run, "SupervisorTask", STACK_SUPERVISOR, NULL,
                          PRIO_SUPERVISOR, s_supervisor_stack, &s_supervisor_tcb);
  (void)xTaskCreateStatic(TaskDiagLog_Run, "DiagLogTask", STACK_DIAG_LOG, NULL,
                          PRIO_DIAG_LOG, s_diag_log_stack, &s_diag_log_tcb);
}
