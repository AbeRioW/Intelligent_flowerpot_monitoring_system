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
#include "adc.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "oled.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
uint8_t DHT11_ReadData(uint8_t *temperature, uint8_t *humidity);
uint16_t ADC_Read(ADC_HandleTypeDef *hadc);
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
  MX_ADC1_Init();
  MX_ADC2_Init();
  /* USER CODE BEGIN 2 */
  OLED_Init();
	OLED_ShowString(0,0,(uint8_t*)"hello",8,1);
	OLED_Refresh();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    // 读取传感器值
    uint16_t soil_moisture = ADC_Read(&hadc1);
    uint16_t light_value = ADC_Read(&hadc2);
    uint8_t temperature = 0, humidity = 0;
    // 读取DHT11数据，最多尝试3次
    uint8_t retry = 3;
    while(retry-- && !DHT11_ReadData(&temperature, &humidity))
    {
        HAL_Delay(500);
    }
    
    // 显示在OLED上
    OLED_Clear();
    
    // 第一行显示位置为0
    char buffer[32];
    sprintf(buffer, "Soil: %d", soil_moisture);
    OLED_ShowString(0, 0, (uint8_t*)buffer, 8, 1);
    
    // 第二行显示位置为8
    sprintf(buffer, "Light: %d", light_value);
    OLED_ShowString(0, 8, (uint8_t*)buffer, 8, 1);
    
    // 第三行显示位置为16
    sprintf(buffer, "Temp: %dC Hum: %d%%", temperature, humidity);
    OLED_ShowString(0, 16, (uint8_t*)buffer, 8, 1);
    
    OLED_Refresh();
    
    // 延时1秒
    HAL_Delay(1000);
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
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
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

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

// DHT11相关函数
#define DHT11_PORT GPIOB
#define DHT11_PIN GPIO_PIN_5

// 微秒级延时函数（更准确的实现）
void DHT11_Delay_us(uint32_t us)
{
    uint32_t start = HAL_GetTick();
    while((HAL_GetTick() - start) < (us / 1000));
    // 对于小于1ms的延时，使用循环
    if(us < 1000)
    {
        uint32_t ticks = us * (SystemCoreClock / 1000000) / 4;
        while(ticks--);
    }
}

// 发送开始信号
void DHT11_Start(void)
{
    // 配置为输出模式
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = DHT11_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(DHT11_PORT, &GPIO_InitStruct);
    
    // 拉低总线至少18ms
    HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_RESET);
    HAL_Delay(20);
    
    // 拉高总线20-40us
    HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_SET);
    DHT11_Delay_us(30);
    
    // 配置为输入模式
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(DHT11_PORT, &GPIO_InitStruct);
}

// 读取一个位（带超时处理）
uint8_t DHT11_ReadBit(void)
{
    uint32_t timeout = 10000;
    // 等待低电平结束
    while(HAL_GPIO_ReadPin(DHT11_PORT, DHT11_PIN) == GPIO_PIN_RESET && timeout--);
    if(timeout == 0) return 0;
    
    // 延时40us
    DHT11_Delay_us(40);
    
    // 读取数据位
    uint8_t bit = HAL_GPIO_ReadPin(DHT11_PORT, DHT11_PIN);
    
    timeout = 10000;
    // 等待高电平结束
    while(HAL_GPIO_ReadPin(DHT11_PORT, DHT11_PIN) == GPIO_PIN_SET && timeout--);
    
    return bit;
}

// 读取一个字节
uint8_t DHT11_ReadByte(void)
{
    uint8_t byte = 0;
    for(uint8_t i = 0; i < 8; i++)
    {
        byte <<= 1;
        byte |= DHT11_ReadBit();
    }
    return byte;
}

// 读取温湿度数据（带超时处理）
uint8_t DHT11_ReadData(uint8_t *temperature, uint8_t *humidity)
{
    uint8_t buf[5] = {0};
    uint32_t timeout = 10000;
    
    // 发送开始信号
    DHT11_Start();
    
    // 等待DHT11响应
    while(HAL_GPIO_ReadPin(DHT11_PORT, DHT11_PIN) == GPIO_PIN_SET && timeout--);
    if(timeout == 0) return 0;
    
    // 等待低电平结束
    timeout = 10000;
    while(HAL_GPIO_ReadPin(DHT11_PORT, DHT11_PIN) == GPIO_PIN_RESET && timeout--);
    if(timeout == 0) return 0;
    
    // 等待高电平结束
    timeout = 10000;
    while(HAL_GPIO_ReadPin(DHT11_PORT, DHT11_PIN) == GPIO_PIN_SET && timeout--);
    if(timeout == 0) return 0;
    
    // 读取40位数据
    for(uint8_t i = 0; i < 5; i++)
    {
        buf[i] = DHT11_ReadByte();
    }
    
    // 校验数据
    if(buf[0] + buf[1] + buf[2] + buf[3] == buf[4])
    {
        *humidity = buf[0];
        *temperature = buf[2];
        return 1;
    }
    
    return 0;
}

// ADC读取函数
uint16_t ADC_Read(ADC_HandleTypeDef *hadc)
{
    if(HAL_ADC_Start(hadc) != HAL_OK)
    {
        return 0;
    }
    if(HAL_ADC_PollForConversion(hadc, 100) != HAL_OK)
    {
        return 0;
    }
    return HAL_ADC_GetValue(hadc);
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
