# FreeRTOS statique à propriété exclusive de bus et buffers DMA en RAM_D2

Le firmware STM32H723ZGT6 doit orchestrer de façon déterministe deux moteurs pas à pas à 1 kHz, deux bus I2C, un GNSS, une liaison ESP32-C3 et une console debug pendant 48 h en autonomie. Nous isolons la logique applicative dans `App/` (hors de `Core/` généré par CubeMX), utilisons l'API FreeRTOS native avec `TIM6` comme timebase HAL, imposons une allocation 100 % statique (`configSUPPORT_STATIC_ALLOCATION = 1`, zéro `malloc` en runtime) et assignons **un propriétaire exclusif par bus matériel** parmi 6 tâches communiquant par notifications ISR, queues typées et snapshots atomiques (`seqlock`). Tous les buffers DMA vivent dans une section dédiée `.dma_buf` en `RAM_D2` (`0x30000000`, non-cacheable via MPU Region 1) afin de préparer l'activation future des caches sans corruption DMA.

## Considered Options

- **Wrapper CMSIS-RTOS v2 et `heap_4` dynamique en `RAM_D1`** : écarté car plus lourd sur les `TaskNotifications`, moins strict sur la fragmentation mémoire et risqué lors de l'activation ultérieure du D-Cache.
- **Topologie minimale à 3 tâches avec mutex partagés sur les bus** : écartée car un `I2C2` lent ou débranché pourrait retarder la boucle motion ou la liaison ESP32 et provoquer des inversions de priorité.
- **Mélanger le code métier dans `Core/Src/`** : écarté pour rendre les régénérations CubeMX indolores.

## Consequences

- `MotionTask` possède exclusivement `USART1`/`USART3` (en plus de `TIM1`/`TIM8`/`TIM7`) et publie les diagnostics `DRV_STATUS` vers `DiagLogTask` via snapshot, supprimant tout besoin de mutex UART.
- Les priorités NVIC des interruptions appelant FreeRTOS doivent rester `≥ 5` (`LIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5`).
- Le lien `STM32H723ZGTX_FLASH.ld` doit déclarer la section `.dma_buf` en `RAM_D2` (`0x30000000`), car la `DTCMRAM` du Cortex-M7 n'est pas accessible au DMA1/DMA2.
