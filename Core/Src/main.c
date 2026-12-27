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
#include "crsf_decoder.h"
#include <stdbool.h>
#include <string.h>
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
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
volatile uint8_t receiver_lost = 1; //start assumed lost - safest default before first frame ever arrives
volatile uint8_t armed = 0;

#define FAILSAFE_TIMEOUT_MS 300 //silence longer than this = lost
#define THROTTLE_ARM_CHANNEL 4 //pick an AUX channel on your TX for the arm switch - channel index 4 = "AUX1" in most setups, confirm against your TX's channel map
#define THROTTLE_ARM_THRESHOLD 1500 //switch value above this "armed" position
#define THROTTLE_LOW_THRESHOLD 300 //raw CRSF units; ~172-320 range counts as "stick at idle"

pca9685_handle_t pca;

#define RX_DMA_SIZE 128
static uint8_t rx_dma[RX_DMA_SIZE]; //write received bytes here
static uint16_t rx_pos = 0; //next byte that hasn't been read
static CRSF_Decoder crsf; //library state and decoded values
static volatile bool have_frame = false; //boolean if we have data from the controller
static volatile uint32_t last_frame_ms = 0; //when controller data last came
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

//send text over usb
static void usb_send(char *text, int len) {
  uint32_t start = HAL_GetTick();
  while (CDC_Transmit_FS((uint8_t *)text, len) == USBD_BUSY && HAL_GetTick() - start < 10) {} //give up after 10 ms
}

//send reciever data
static void print_receiver(void) {
  static char text[192];
  uint16_t ch[16]; //private copy of the channels

  __disable_irq(); //stop values changing mid-copy by disabling interrupts
  memcpy(ch, crsf.channels, sizeof(ch)); //copy the decoded channels into ch
  uint32_t frame_ms = last_frame_ms;
  bool got = have_frame;
  __enable_irq(); //enable interrupts again

  receiver_lost = !got || (HAL_GetTick() - frame_ms > FAILSAFE_TIMEOUT_MS);
  int len = snprintf(text, sizeof(text), //build the line
      "LOST: %u R:%u P:%u T:%u Y:%u CH5:%u CH6:%u CH7:%u CH8:%u CH9:%u CH10:%u\r\n",
      receiver_lost, ch[0], ch[1], ch[2], ch[3], ch[4], ch[5], ch[6], ch[7], ch[8], ch[9]);

  usb_send(text, len);
}

//send imu data
static void print_imu(icm42688p_status_t status) {
  static char text[128];
  icm42688p_sample_t s; //holds one set of readings
  int len;

  //read only in initialization worked
  if (status == ICM42688P_OK && icm42688p_read_sample(&s) == ICM42688P_OK) {
    len = snprintf(text, sizeof(text), "A: %d %d %d | G: %d %d %d | T: %d\r\n",
        s.ax, s.ay, s.az, s.gx, s.gy, s.gz, s.temp);
  } else {
    len = snprintf(text, sizeof(text), "IMU error, init status: %d\r\n", status);
  }
  
  usb_send(text, len);
}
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
	icm42688p_status_t imu_status = icm42688p_init();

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

  if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma, RX_DMA_SIZE) != HAL_OK) Error_Handler();

  HAL_Delay(1);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */

  while (1)
  {

    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    static uint32_t last_print = 0;

    if (HAL_GetTick() - last_print >= 200) { //five times a second
      last_print = HAL_GetTick();

      print_receiver();
      print_imu(imu_status);
    }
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

//HAL calls this when new bytes arrive
//Size = how far the buffer is filled
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size) {
  if (huart->Instance != USART2) return; //ignore other UARTS

  while (rx_pos < Size) { //only the new bytes
    //feed one byte and then move to the next
    if (CRSF_Feed(&crsf, rx_dma[rx_pos++]) == CRSF_FRAME_CHANNELS) {
      last_frame_ms = HAL_GetTick(); //full valid stick frame
      have_frame = true;
    }
  }
  
  if (rx_pos >= RX_DMA_SIZE) rx_pos = 0; //wrap back
}

//called by HAL after a UART error
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart) {
  if (huart->Instance != USART2) return; //ignore other UARTS
  HAL_UART_AbortReceive(&huart2); //stop the broken reception
  CRSF_ResetParser(&crsf); //reset and drop half-read frames
  rx_pos = 0; //reset buffer position
  HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma, RX_DMA_SIZE); //restart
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
  
  //set motor speeds to 0 (1000-2000)
  __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 1000);
	__HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, 1000);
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
