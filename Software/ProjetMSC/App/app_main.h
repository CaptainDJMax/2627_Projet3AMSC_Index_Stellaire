#ifndef APP_MAIN_H
#define APP_MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Early hardware/BSP initialization called from main() before RTOS start.
 */
void App_Init(void);

/**
 * @brief Create the 6 static native FreeRTOS application tasks.
 *        Called from MX_FREERTOS_Init().
 */
void App_Start(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_MAIN_H */
