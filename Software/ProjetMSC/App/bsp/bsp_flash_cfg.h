#ifndef BSP_FLASH_CFG_H
#define BSP_FLASH_CFG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "main.h"
#include "tasks/app_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_FLASH_CFG_ADDR   0x080E0000UL /* Bank 1, Sector 7 (128 KB) */
#define BSP_FLASH_CFG_SECTOR FLASH_SECTOR_7

uint32_t BSP_FlashCfg_Crc32(const uint8_t *data, size_t len);
bool BSP_FlashCfg_Load(app_config_t *out);
HAL_StatusTypeDef BSP_FlashCfg_Save(const app_config_t *cfg);

#ifdef __cplusplus
}
#endif

#endif /* BSP_FLASH_CFG_H */
