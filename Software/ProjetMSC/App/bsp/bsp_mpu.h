#ifndef BSP_MPU_H
#define BSP_MPU_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Configure MPU Region 1 for RAM_D2 (0x30000000, 32 KB) as
 *        non-cacheable, shareable, execute-never for safe DMA buffers.
 */
void BSP_MPU_ConfigRamD2(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_MPU_H */
