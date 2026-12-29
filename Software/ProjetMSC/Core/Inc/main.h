/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32h7xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define IMU_M_EXTI2_Pin GPIO_PIN_2
#define IMU_M_EXTI2_GPIO_Port GPIOE
#define IMU_F_I2C2_SDA_Pin GPIO_PIN_0
#define IMU_F_I2C2_SDA_GPIO_Port GPIOF
#define IMU_F_I2C2_SCL_Pin GPIO_PIN_1
#define IMU_F_I2C2_SCL_GPIO_Port GPIOF
#define SCREEN_SPI5_NSS_Pin GPIO_PIN_6
#define SCREEN_SPI5_NSS_GPIO_Port GPIOF
#define SCREEN_SPI5_SCK_Pin GPIO_PIN_7
#define SCREEN_SPI5_SCK_GPIO_Port GPIOF
#define SCREEN_SPI5_MISO_Pin GPIO_PIN_8
#define SCREEN_SPI5_MISO_GPIO_Port GPIOF
#define SCREEN_SPI5_MOSI_Pin GPIO_PIN_9
#define SCREEN_SPI5_MOSI_GPIO_Port GPIOF
#define SCREEN_RST_GPIO_Output_Pin GPIO_PIN_10
#define SCREEN_RST_GPIO_Output_GPIO_Port GPIOF
#define JOYSTICK_ADC1_INP10_Pin GPIO_PIN_0
#define JOYSTICK_ADC1_INP10_GPIO_Port GPIOC
#define JOYSTICK_ADC1_INP11_Pin GPIO_PIN_1
#define JOYSTICK_ADC1_INP11_GPIO_Port GPIOC
#define JOYSTICK_GPIO_Input_Pin GPIO_PIN_2
#define JOYSTICK_GPIO_Input_GPIO_Port GPIOC
#define ETAT_B_ON_OFF_GPIO_Input_Pin GPIO_PIN_3
#define ETAT_B_ON_OFF_GPIO_Input_GPIO_Port GPIOC
#define ID_EXT_ADC1_INP14_Pin GPIO_PIN_2
#define ID_EXT_ADC1_INP14_GPIO_Port GPIOA
#define TACTIL_SPI6_NSS_Pin GPIO_PIN_4
#define TACTIL_SPI6_NSS_GPIO_Port GPIOA
#define TACTIL_SPI6_SCK_Pin GPIO_PIN_5
#define TACTIL_SPI6_SCK_GPIO_Port GPIOA
#define TACTIL_SPI6_MISO_Pin GPIO_PIN_6
#define TACTIL_SPI6_MISO_GPIO_Port GPIOA
#define TACTIL_SPI6_MOSI_Pin GPIO_PIN_7
#define TACTIL_SPI6_MOSI_GPIO_Port GPIOA
#define TACTIL_GPIO_EXTI4_Pin GPIO_PIN_4
#define TACTIL_GPIO_EXTI4_GPIO_Port GPIOC
#define BONUS1_GPIO_Pin GPIO_PIN_0
#define BONUS1_GPIO_GPIO_Port GPIOB
#define JTAG_UART9_RX_Pin GPIO_PIN_0
#define JTAG_UART9_RX_GPIO_Port GPIOG
#define JTAG_UART9_TX_Pin GPIO_PIN_1
#define JTAG_UART9_TX_GPIO_Port GPIOG
#define STEPPER_EL_TIM1_CH1_Pin GPIO_PIN_9
#define STEPPER_EL_TIM1_CH1_GPIO_Port GPIOE
#define TMC2209_EL_ENABLE_GPIO_Output_Pin GPIO_PIN_10
#define TMC2209_EL_ENABLE_GPIO_Output_GPIO_Port GPIOE
#define TMC2209_EL_SPREAD_GPIO_Output_Pin GPIO_PIN_11
#define TMC2209_EL_SPREAD_GPIO_Output_GPIO_Port GPIOE
#define TMC2209_EL_DIR_GPIO_Output_Pin GPIO_PIN_12
#define TMC2209_EL_DIR_GPIO_Output_GPIO_Port GPIOE
#define TMC2209_EL_MS1_GPIO_Output_Pin GPIO_PIN_13
#define TMC2209_EL_MS1_GPIO_Output_GPIO_Port GPIOE
#define TMC2209_EL_MS2_GPIO_Output_Pin GPIO_PIN_14
#define TMC2209_EL_MS2_GPIO_Output_GPIO_Port GPIOE
#define TMC2209_EL_DIAG_GPIO_Input_Pin GPIO_PIN_15
#define TMC2209_EL_DIAG_GPIO_Input_GPIO_Port GPIOE
#define TMC2209_EL_INDEX_GPIO_Input_Pin GPIO_PIN_10
#define TMC2209_EL_INDEX_GPIO_Input_GPIO_Port GPIOB
#define TMC2209_EL_USART3_RX_Pin GPIO_PIN_11
#define TMC2209_EL_USART3_RX_GPIO_Port GPIOB
#define GNSS_UART5_RX_Pin GPIO_PIN_12
#define GNSS_UART5_RX_GPIO_Port GPIOB
#define GNSS_UART5_TX_Pin GPIO_PIN_13
#define GNSS_UART5_TX_GPIO_Port GPIOB
#define TMC2209_AZ_USART1_TX_Pin GPIO_PIN_14
#define TMC2209_AZ_USART1_TX_GPIO_Port GPIOB
#define TMC2209_AZ_USART1_RX_Pin GPIO_PIN_15
#define TMC2209_AZ_USART1_RX_GPIO_Port GPIOB
#define TMC2209_EL_USART3_TX_Pin GPIO_PIN_8
#define TMC2209_EL_USART3_TX_GPIO_Port GPIOD
#define TMC2209_EL_STDBY_GPIO_Output_Pin GPIO_PIN_9
#define TMC2209_EL_STDBY_GPIO_Output_GPIO_Port GPIOD
#define LED1_ETAT_GPIO_Output_Pin GPIO_PIN_12
#define LED1_ETAT_GPIO_Output_GPIO_Port GPIOD
#define TMC2209_AZ_STDBY_GPIO_Output_Pin GPIO_PIN_14
#define TMC2209_AZ_STDBY_GPIO_Output_GPIO_Port GPIOD
#define TMC2209_AZ_INDEX_GPIO_Input_Pin GPIO_PIN_15
#define TMC2209_AZ_INDEX_GPIO_Input_GPIO_Port GPIOD
#define TMC2209_AZ_DIAG_GPIO_Input_Pin GPIO_PIN_2
#define TMC2209_AZ_DIAG_GPIO_Input_GPIO_Port GPIOG
#define TMC2209_AZ_MS2_GPIO_Output_Pin GPIO_PIN_3
#define TMC2209_AZ_MS2_GPIO_Output_GPIO_Port GPIOG
#define TMC2209_AZ_MS1_GPIO_Output_Pin GPIO_PIN_4
#define TMC2209_AZ_MS1_GPIO_Output_GPIO_Port GPIOG
#define TMC2209_AZ_DIR_GPIO_Output_Pin GPIO_PIN_5
#define TMC2209_AZ_DIR_GPIO_Output_GPIO_Port GPIOG
#define TMC2209_AZ_SPREAD_GPIO_Output_Pin GPIO_PIN_6
#define TMC2209_AZ_SPREAD_GPIO_Output_GPIO_Port GPIOG
#define TMC2209_AZ_ENABLE_GPIO_Output_Pin GPIO_PIN_7
#define TMC2209_AZ_ENABLE_GPIO_Output_GPIO_Port GPIOG
#define STEPPER_AZ_TIM8_CH1_Pin GPIO_PIN_6
#define STEPPER_AZ_TIM8_CH1_GPIO_Port GPIOC
#define SD_DETECT_Pin GPIO_PIN_7
#define SD_DETECT_GPIO_Port GPIOC
#define SD_D0_Pin GPIO_PIN_8
#define SD_D0_GPIO_Port GPIOC
#define SD_D1_Pin GPIO_PIN_9
#define SD_D1_GPIO_Port GPIOC
#define ESP32_UART7_RX_Pin GPIO_PIN_8
#define ESP32_UART7_RX_GPIO_Port GPIOA
#define DEBUG_JTMS_SWDIO_Pin GPIO_PIN_13
#define DEBUG_JTMS_SWDIO_GPIO_Port GPIOA
#define DEBUG_JTCK_SWCLK_Pin GPIO_PIN_14
#define DEBUG_JTCK_SWCLK_GPIO_Port GPIOA
#define ESP32_UART7_TX_Pin GPIO_PIN_15
#define ESP32_UART7_TX_GPIO_Port GPIOA
#define SD_D2_Pin GPIO_PIN_10
#define SD_D2_GPIO_Port GPIOC
#define SD_D3_Pin GPIO_PIN_11
#define SD_D3_GPIO_Port GPIOC
#define SD_CK_Pin GPIO_PIN_12
#define SD_CK_GPIO_Port GPIOC
#define LoRa_NRST_STM_GPIO_Output_Pin GPIO_PIN_0
#define LoRa_NRST_STM_GPIO_Output_GPIO_Port GPIOD
#define SD_CMD_Pin GPIO_PIN_2
#define SD_CMD_GPIO_Port GPIOD
#define LoRa_SPI1_MOSI_Pin GPIO_PIN_7
#define LoRa_SPI1_MOSI_GPIO_Port GPIOD
#define LoRa_SPI1_MISO_Pin GPIO_PIN_9
#define LoRa_SPI1_MISO_GPIO_Port GPIOG
#define LoRa_SPI1_NSS_Pin GPIO_PIN_10
#define LoRa_SPI1_NSS_GPIO_Port GPIOG
#define LoRa_SPI1_SCK_Pin GPIO_PIN_11
#define LoRa_SPI1_SCK_GPIO_Port GPIOG
#define LoRa_DIO0_STM_GPIO_EXTI12_Pin GPIO_PIN_12
#define LoRa_DIO0_STM_GPIO_EXTI12_GPIO_Port GPIOG
#define DEBUG_JTDO_SWO_Pin GPIO_PIN_3
#define DEBUG_JTDO_SWO_GPIO_Port GPIOB
#define IMU_M_I2C1_SCL_Pin GPIO_PIN_6
#define IMU_M_I2C1_SCL_GPIO_Port GPIOB
#define IMU_M_I2C1_SDA_Pin GPIO_PIN_7
#define IMU_M_I2C1_SDA_GPIO_Port GPIOB
#define LIDAR_UART8_RX_Pin GPIO_PIN_0
#define LIDAR_UART8_RX_GPIO_Port GPIOE
#define LIDAR_UART8_TX_Pin GPIO_PIN_1
#define LIDAR_UART8_TX_GPIO_Port GPIOE

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
