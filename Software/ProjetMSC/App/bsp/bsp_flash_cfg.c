#include "bsp/bsp_flash_cfg.h"

#include <stddef.h>
#include <string.h>

#define FLASH_WORD_BYTES 32U

uint32_t BSP_FlashCfg_Crc32(const uint8_t *data, size_t len)
{
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t i = 0U; i < len; i++)
  {
    crc ^= (uint32_t)data[i];
    for (uint8_t b = 0U; b < 8U; b++)
    {
      if ((crc & 1UL) != 0UL)
      {
        crc = (crc >> 1U) ^ 0xEDB88320UL;
      }
      else
      {
        crc >>= 1U;
      }
    }
  }
  return ~crc;
}

bool BSP_FlashCfg_Load(app_config_t *out)
{
  if (out == NULL)
  {
    return false;
  }

  const app_config_t *flash_cfg = (const app_config_t *)BSP_FLASH_CFG_ADDR;
  if ((flash_cfg->magic == APP_CONFIG_MAGIC) &&
      (flash_cfg->version == APP_CONFIG_VERSION))
  {
    uint32_t calc = BSP_FlashCfg_Crc32((const uint8_t *)flash_cfg,
                                       offsetof(app_config_t, crc32));
    if (calc == flash_cfg->crc32)
    {
      *out = *flash_cfg;
      return true;
    }
  }

  AppState_ConfigSetDefaults(out);
  return false;
}

HAL_StatusTypeDef BSP_FlashCfg_Save(const app_config_t *cfg)
{
  if (cfg == NULL)
  {
    return HAL_ERROR;
  }

  enum { STAGING_SIZE = ((sizeof(app_config_t) + FLASH_WORD_BYTES - 1U) / FLASH_WORD_BYTES) * FLASH_WORD_BYTES };
  uint8_t __attribute__((aligned(32))) staging[STAGING_SIZE];
  memset(staging, 0xFF, sizeof(staging));

  app_config_t copy = *cfg;
  copy.magic   = APP_CONFIG_MAGIC;
  copy.version = APP_CONFIG_VERSION;
  copy.crc32   = BSP_FlashCfg_Crc32((const uint8_t *)&copy,
                                    offsetof(app_config_t, crc32));
  memcpy(staging, &copy, sizeof(copy));

  HAL_StatusTypeDef st = HAL_FLASH_Unlock();
  if (st != HAL_OK)
  {
    return st;
  }

  FLASH_EraseInitTypeDef erase = {0};
  uint32_t sector_err = 0U;
  erase.TypeErase    = FLASH_TYPEERASE_SECTORS;
  erase.Banks        = FLASH_BANK_1;
  erase.Sector       = BSP_FLASH_CFG_SECTOR;
  erase.NbSectors    = 1U;
  erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;

  st = HAL_FLASHEx_Erase(&erase, &sector_err);
  if (st != HAL_OK)
  {
    (void)HAL_FLASH_Lock();
    return st;
  }

  for (size_t off = 0U; off < sizeof(staging); off += FLASH_WORD_BYTES)
  {
    st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_FLASHWORD,
                           BSP_FLASH_CFG_ADDR + (uint32_t)off,
                           (uint32_t)&staging[off]);
    if (st != HAL_OK)
    {
      break;
    }
  }

  (void)HAL_FLASH_Lock();
  return st;
}
