#include "bsp/bsp_mpu.h"

#include "main.h"

void BSP_MPU_ConfigRamD2(void)
{
  /* STM32H723 resets D2 SRAM1/SRAM2 clocks to OFF unless enabled */
  __HAL_RCC_D2SRAM1_CLK_ENABLE();
  __HAL_RCC_D2SRAM2_CLK_ENABLE();

  MPU_Region_InitTypeDef mpu_init = {0};

  HAL_MPU_Disable();

  /* Region 1: RAM_D2 (0x30000000, 32 KB) - Normal Non-Cacheable for DMA buffers */
  mpu_init.Enable = MPU_REGION_ENABLE;
  mpu_init.Number = MPU_REGION_NUMBER1;
  mpu_init.BaseAddress = 0x30000000UL;
  mpu_init.Size = MPU_REGION_SIZE_32KB;
  mpu_init.SubRegionDisable = 0x00U;
  mpu_init.TypeExtField = MPU_TEX_LEVEL1;
  mpu_init.AccessPermission = MPU_REGION_FULL_ACCESS;
  mpu_init.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  mpu_init.IsShareable = MPU_ACCESS_SHAREABLE;
  mpu_init.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  mpu_init.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&mpu_init);
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}
