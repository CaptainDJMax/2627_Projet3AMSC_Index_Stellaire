/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    gpio.c
  * @brief   This file provides code for the configuration
  *          of all used GPIO pins.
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

/* Includes ------------------------------------------------------------------*/
#include "gpio.h"

/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/*----------------------------------------------------------------------------*/
/* Configure GPIO                                                             */
/*----------------------------------------------------------------------------*/
/* USER CODE BEGIN 1 */

/* USER CODE END 1 */

/** Configure pins as
        * Analog
        * Input
        * Output
        * EVENT_OUT
        * EXTI
*/
void MX_GPIO_Init(void)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOF, SCREEN_SPI5_NSS_Pin|SCREEN_RST_GPIO_Output_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(TACTIL_SPI6_NSS_GPIO_Port, TACTIL_SPI6_NSS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(BONUS1_GPIO_GPIO_Port, BONUS1_GPIO_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(TMC2209_EL_ENABLE_GPIO_Output_GPIO_Port, TMC2209_EL_ENABLE_GPIO_Output_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, TMC2209_EL_SPREAD_GPIO_Output_Pin|TMC2209_EL_DIR_GPIO_Output_Pin|TMC2209_EL_MS1_GPIO_Output_Pin|TMC2209_EL_MS2_GPIO_Output_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOD, TMC2209_EL_STDBY_GPIO_Output_Pin|LED1_ETAT_GPIO_Output_Pin|TMC2209_AZ_STDBY_GPIO_Output_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOG, TMC2209_AZ_MS2_GPIO_Output_Pin|TMC2209_AZ_MS1_GPIO_Output_Pin|TMC2209_AZ_DIR_GPIO_Output_Pin|TMC2209_AZ_SPREAD_GPIO_Output_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOG, TMC2209_AZ_ENABLE_GPIO_Output_Pin|LoRa_SPI1_NSS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LoRa_NRST_STM_GPIO_Output_GPIO_Port, LoRa_NRST_STM_GPIO_Output_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin : IMU_M_EXTI2_Pin */
  GPIO_InitStruct.Pin = IMU_M_EXTI2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(IMU_M_EXTI2_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : SCREEN_SPI5_NSS_Pin SCREEN_RST_GPIO_Output_Pin */
  GPIO_InitStruct.Pin = SCREEN_SPI5_NSS_Pin|SCREEN_RST_GPIO_Output_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);

  /*Configure GPIO pins : JOYSTICK_GPIO_Input_Pin ETAT_B_ON_OFF_GPIO_Input_Pin SD_DETECT_Pin */
  GPIO_InitStruct.Pin = JOYSTICK_GPIO_Input_Pin|ETAT_B_ON_OFF_GPIO_Input_Pin|SD_DETECT_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : TACTIL_SPI6_NSS_Pin */
  GPIO_InitStruct.Pin = TACTIL_SPI6_NSS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(TACTIL_SPI6_NSS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : TACTIL_GPIO_EXTI4_Pin */
  GPIO_InitStruct.Pin = TACTIL_GPIO_EXTI4_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(TACTIL_GPIO_EXTI4_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : BONUS1_GPIO_Pin */
  GPIO_InitStruct.Pin = BONUS1_GPIO_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(BONUS1_GPIO_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : TMC2209_EL_ENABLE_GPIO_Output_Pin TMC2209_EL_SPREAD_GPIO_Output_Pin TMC2209_EL_DIR_GPIO_Output_Pin TMC2209_EL_MS1_GPIO_Output_Pin
                           TMC2209_EL_MS2_GPIO_Output_Pin */
  GPIO_InitStruct.Pin = TMC2209_EL_ENABLE_GPIO_Output_Pin|TMC2209_EL_SPREAD_GPIO_Output_Pin|TMC2209_EL_DIR_GPIO_Output_Pin|TMC2209_EL_MS1_GPIO_Output_Pin
                          |TMC2209_EL_MS2_GPIO_Output_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pin : TMC2209_EL_DIAG_GPIO_Input_Pin */
  GPIO_InitStruct.Pin = TMC2209_EL_DIAG_GPIO_Input_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(TMC2209_EL_DIAG_GPIO_Input_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : TMC2209_EL_INDEX_GPIO_Input_Pin */
  GPIO_InitStruct.Pin = TMC2209_EL_INDEX_GPIO_Input_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(TMC2209_EL_INDEX_GPIO_Input_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : TMC2209_EL_STDBY_GPIO_Output_Pin LED1_ETAT_GPIO_Output_Pin TMC2209_AZ_STDBY_GPIO_Output_Pin */
  GPIO_InitStruct.Pin = TMC2209_EL_STDBY_GPIO_Output_Pin|LED1_ETAT_GPIO_Output_Pin|TMC2209_AZ_STDBY_GPIO_Output_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pin : TMC2209_AZ_INDEX_GPIO_Input_Pin */
  GPIO_InitStruct.Pin = TMC2209_AZ_INDEX_GPIO_Input_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(TMC2209_AZ_INDEX_GPIO_Input_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : TMC2209_AZ_DIAG_GPIO_Input_Pin */
  GPIO_InitStruct.Pin = TMC2209_AZ_DIAG_GPIO_Input_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(TMC2209_AZ_DIAG_GPIO_Input_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : TMC2209_AZ_MS2_GPIO_Output_Pin TMC2209_AZ_MS1_GPIO_Output_Pin TMC2209_AZ_DIR_GPIO_Output_Pin TMC2209_AZ_SPREAD_GPIO_Output_Pin
                           TMC2209_AZ_ENABLE_GPIO_Output_Pin LoRa_SPI1_NSS_Pin */
  GPIO_InitStruct.Pin = TMC2209_AZ_MS2_GPIO_Output_Pin|TMC2209_AZ_MS1_GPIO_Output_Pin|TMC2209_AZ_DIR_GPIO_Output_Pin|TMC2209_AZ_SPREAD_GPIO_Output_Pin
                          |TMC2209_AZ_ENABLE_GPIO_Output_Pin|LoRa_SPI1_NSS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOG, &GPIO_InitStruct);

  /*Configure GPIO pin : LoRa_NRST_STM_GPIO_Output_Pin */
  GPIO_InitStruct.Pin = LoRa_NRST_STM_GPIO_Output_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_OD;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LoRa_NRST_STM_GPIO_Output_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LoRa_DIO0_STM_GPIO_EXTI12_Pin */
  GPIO_InitStruct.Pin = LoRa_DIO0_STM_GPIO_EXTI12_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(LoRa_DIO0_STM_GPIO_EXTI12_GPIO_Port, &GPIO_InitStruct);

}

/* USER CODE BEGIN 2 */

/* USER CODE END 2 */
