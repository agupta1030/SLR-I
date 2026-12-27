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
#include "dma.h"
#include "i2c.h"
#include "spi.h"
#include "tim.h"
#include "usart.h"
#include "usb_device.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "usbd_cdc_if.h"
#include <stdio.h>
#include <math.h>
#include "pca9685.h"
#include "icm42688p.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define GYRO_SPI_READ  0x80  // 1000 0000 (Sets MSB to 1)
#define GYRO_SPI_WRITE 0x7F  // 0111 1111 (Clears MSB to 0)
#define CRSF_BUF_SIZE 64

#define PCA9685_ADDR 		(0x40 << 1)
#define PCA9685_MODE1 		0x00
#define PCA9685_MODE2 		0x01
#define PCA9685_PRESCALE 	0xFE

#define FILTER_ALPHA 0.98f
#define RAD_TO_DEG 57.2957795f        // 180/pi for conversion
#define GYRO_FULL_SCALE_DPS 2000.0f   // 

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
volatile uint8_t gyro_data_ready = 0;
volatile uint32_t now_cycles = 0;
uint32_t last_cycles = 0;

uint8_t crsf_rx_buf[CRSF_BUF_SIZE];
uint16_t crsf_channels[16];
volatile uint8_t crsf_frame_ready = 0;

volatile uint32_t last_crsf_cycles = 0;
volatile uint8_t receiver_lost = 1; //start assumed lost - safest default before first frame ever arrives
#define FAILSAFE_TIMEOUT_MS 300

volatile uint8_t armed = 0;
#define THROTTLE_ARM_CHANNEL 4 //pick an AUX channel on your TX for the arm switch - channel index 4 = "AUX1" in most setups, confirm against your TX's channel map
#define THROTTLE_ARM_THRESHOLD 1500 //switch value above this "armed" position
#define THROTTLE_LOW_THRESHOLD 300 //raw CRSF units; ~172-320 range counts as "stick at idle"

volatile uint32_t imu_period_cycles = 0;

static uint32_t last_interrupt_cycles = 0;
static uint8_t is_first_interrupt = 1;

pca9685_handle_t pca;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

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
  uint8_t tx_address;
  uint8_t rx_response;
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
  MX_DMA_Init();
  MX_I2C1_Init();
  MX_SPI1_Init();
  MX_SPI2_Init();
  MX_USART2_UART_Init();
  MX_TIM2_Init();
  MX_TIM4_Init();
  MX_TIM6_Init();
  MX_USB_DEVICE_Init();
  /* USER CODE BEGIN 2 */

  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

	icm42688p_status_t imu_status = icm42688p_init();
	icm42688p_sample_t sample;

	if (imu_status != ICM42688P_OK)
	{
	    Error_Handler();
	}

	pca.i2c_handle = &hi2c1;
	pca.device_address = PCA9685_ADDR;
	pca.inverted = false;

	if(!pca9685_init(&pca)) {
		Error_Handler();
	}

	if(!pca9685_set_pwm_frequency(&pca, 50)) {
		Error_Handler();
	}

	__HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 1000);
	__HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, 1000);

	if (HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1) != HAL_OK) Error_Handler();
	if (HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_2) != HAL_OK) Error_Handler();

	HAL_Delay(1);

  float tilt_x_deg = 0.0f; 
  float tilt_y_deg = 0.0f; 
  float tilt_z_deg = 0.0f; 
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */

  while (1)
  {

    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    static char buffer[128];
    if (gyro_data_ready) {
      gyro_data_ready = 0;

      //calculate time between interrupts in seconds
      float dt = (float) imu_period_cycles / (float) SystemCoreClock;

      if (icm42688p_read_sample(&sample) == ICM42688P_OK) {
        // DEBUGGING
        int len = snprintf(buffer, sizeof(buffer),
                "ax: %d ay: %d az: %d\r\n",
                sample.ax, sample.ay, sample.az);
        CDC_Transmit_FS((uint8_t *)buffer, len);

        len = snprintf(buffer, sizeof(buffer),
                "gx: %d | gy: %d | gz: %d\r\n",
                sample.gx, sample.gy, sample.gz);
        CDC_Transmit_FS((uint8_t *)buffer, len);

        len = snprintf(buffer, sizeof(buffer), "TEMP: %d\r\n", sample.temp);
        CDC_Transmit_FS((uint8_t *)buffer, len);

        float gyro_x_dps = (float)sample.gx / 16.384f;  // rotation rate per second (16.384 converion factor from counts to dps)
        float delta_x_deg = gyro_x_dps * dt;            // estimated change in angle

        float gyro_y_dps = (float)sample.gy / 16.384f;
        float delta_y_deg = gyro_y_dps * dt;

        float gyro_z_dps = (float)sample.gz / 16.384f;
        float delta_z_deg = gyro_z_dps * dt;

        // Using GYRO ONLY data (no filter)
        // tilt_x_deg += delta_x_deg;
        // tilt_y_deg += delta_y_deg;
        // tilt_z_deg += delta_z_deg;

        float accel_tilt_x_deg = atan2f((float)sample.ay, (float)sample.az) * RAD_TO_DEG;
        float predicted_x_deg = tilt_x_deg + delta_x_deg;
        tilt_x_deg = FILTER_ALPHA * predicted_x_deg + (1.00f - FILTER_ALPHA) * accel_tilt_x_deg;

        float accel_tilt_y_deg = atan2f(-(float)sample.ax, (float)sample.az) * RAD_TO_DEG;
        float predicted_y_deg = tilt_y_deg + delta_y_deg;
        tilt_y_deg = FILTER_ALPHA * predicted_y_deg + (1.00f - FILTER_ALPHA) * accel_tilt_y_deg;

        // Integrate Z gyro only because gravity gives no yaw (z-axis) reference
        tilt_z_deg += delta_z_deg;

        static uint32_t last_print_ms = 0;
        uint32_t now_ms = HAL_GetTick(); // ms elapsed since microcontroller started

        if (now_ms - last_print_ms >= 100u) {
          last_print_ms = now_ms;

          int len = snprintf(buffer, sizeof(buffer),
                            "X: %.2f deg Y: %.2f deg Z: %.2f deg \r\n",
                            tilt_x_deg, tilt_y_deg, tilt_z_deg);

          if (len > 0 && len < (int)sizeof(buffer)) {
            CDC_Transmit_FS((uint8_t *)buffer, (uint16_t)len);
          }
        }

      } else {
        static char msg[] = "IMU read failed\r\n";
        CDC_Transmit_FS((uint8_t *)msg, sizeof(msg) - 1);
      }
    } else {
      int len = snprintf(buffer, sizeof(buffer),
            "IMU initialization failed: %d\r\n",
            imu_status);
      CDC_Transmit_FS((uint8_t *)buffer, len);
    }

    // if (!pca9685_set_channel_pwm_times(&pca, 0, 0, 287)) {
    // Error_Handler();
    // }

    // HAL_Delay(1000);

    // if (!pca9685_set_channel_pwm_times(&pca, 0, 0, 328)) {
    // Error_Handler();
    // }

    // HAL_Delay(1000);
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
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 216;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Activate the Over-Drive mode
  */
  if (HAL_PWREx_EnableOverDrive() != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_7) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

// Counts CPU cycles between two IMU events
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin != IMU_INT_Pin) {    // confirm interrupt came from IMU pin
    return;
  }

  uint32_t now = DWT->CYCCNT;       // current cycles

  if (is_first_interrupt == 0) {    // confirm mulitple readings so theres two values to do calculations
    imu_period_cycles = now - last_interrupt_cycles;
    gyro_data_ready = 1;
  }

  last_interrupt_cycles = now;
  is_first_interrupt = 0;
}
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
