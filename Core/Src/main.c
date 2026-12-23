/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
#include "main.h"
#include "spi.h"
#include "stm32f4xx.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_gpio.h"
#include "tim.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>

#include "pwm.h"
#include "max31855.h"
#include "pid.h"
#include "utilities.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define MS_READ_FREQ              500
#define MS_BUTTON_FILTER          200
#define MS_SPI_READ_TIMEOUT       2
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
volatile Pwm_t pwm;
max31855_t th_sensor;
GPIO_cs_t cs_pin = 
{
  .GPIOx = SPI_CS_GPIO_Port,
  .GPIO_Pin = SPI_CS_Pin
};

pid_t r_pid;

filter_t button_filter;
filter_t tSensor_filter;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
extern void initialise_monitor_handles(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_TIM11_Init();
  MX_SPI1_Init();
  /* USER CODE BEGIN 2 */
  initialise_monitor_handles();

  bool enable_res = false;

  filter_init(&button_filter, MS_BUTTON_FILTER);
  filter_init(&tSensor_filter, MS_READ_FREQ);

  pid_init(&r_pid, 50.0, 5.0, 7.0, 0.001, 0.0, 500, DIRECT);
  pid_set_mode(&r_pid, AUTO_MODE);

  pwm_init(&pwm, htim11.Init.Period);

  HAL_TIM_Base_Start_IT(&htim11);

  max31855_init(&th_sensor, &hspi1, &cs_pin, MS_SPI_READ_TIMEOUT);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    if (filter_state(&button_filter) == READY)
    {
      GPIO_PinState pin_state = HAL_GPIO_ReadPin(reset_button_GPIO_Port, reset_button_Pin);

      if (pin_state == GPIO_PIN_RESET)
      {
        enable_res ^= 1;
      }
    }

    if (filter_state(&tSensor_filter) == READY)
    {
      max31855_read(&th_sensor);

      printf("Temperatura letta: %.2f, Termine integrale: %.2f, Uscita: %.2f, SP: %.4f, enable: %d\n", th_sensor.data.tc_temperature, 
                                      r_pid.pid_calc.i_term, r_pid.output, r_pid.pid_ramp.sp_ramp, enable_res);

      uint16_t status_word = max31855_get_status(&th_sensor);
      uint8_t failed_read_num = max31855_get_failed_read(&th_sensor);
    
      if ((status_word & 0x2) || (((status_word >> 5) & 0x1) == true) || (failed_read_num > 4))
      {
        enable_res = false;
      }
      else
      {
        pid_upd_input(&r_pid, max31855_get_tcTemperature(&th_sensor));
      }
    }

    if (enable_res == false)
    {
      pid_set_mode(&r_pid, MAN_MODE);
      pid_set_output(&r_pid, 0.0);
    }
    else
    {
      if (pid_get_first_start(&r_pid))
      {
        pid_set_init_ramp_val(&r_pid, max31855_get_tcTemperature(&th_sensor));
        pid_set_first_start(&r_pid, false);
      } 
      pid_set_mode(&r_pid, AUTO_MODE);
    }

    pid_compute(&r_pid);

    pwm_set_new_duty(&pwm, pid_get_output(&r_pid));

    if (pwm_out_ctrl(&pwm, htim11.Instance->CNT))
    {
      HAL_GPIO_WritePin(Led_GPIO_Port, Led_Pin, GPIO_PIN_RESET);
      HAL_GPIO_WritePin(r_pin_GPIO_Port, r_pin_Pin, GPIO_PIN_SET);
    }
    else
    {
      HAL_GPIO_WritePin(Led_GPIO_Port, Led_Pin, GPIO_PIN_SET);
      HAL_GPIO_WritePin(r_pin_GPIO_Port, r_pin_Pin, GPIO_PIN_RESET);
    }

    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 25;
  RCC_OscInitStruct.PLL.PLLN = 192;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
