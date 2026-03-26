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
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "oled.h"
#include "stm32f1xx_hal_flash.h"
#include "usart.h"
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

// 阈值结构体
typedef struct {
    uint16_t soil_threshold;     // 土壤湿度阈值
    uint16_t light_threshold;    // 光照亮度阈值
    uint8_t temp_threshold;      // 温度阈值
    uint8_t hum_threshold;       // 湿度阈值
} Thresholds;

// 阈值变量
Thresholds thresholds = {
    .soil_threshold = 2500,      // 默认值
    .light_threshold = 2500,     // 默认值
    .temp_threshold = 25,        // 默认值
    .hum_threshold = 50          // 默认值
};

// Flash存储地址（使用STM32F103的最后一页）
#define FLASH_USER_START_ADDR   ((uint32_t)0x0801FC00)  // 128KB Flash的最后一页开始地址
#define FLASH_USER_END_ADDR     ((uint32_t)0x08020000)  // 结束地址

// 按键状态
volatile uint8_t key1_pressed = 0;
volatile uint8_t key2_pressed = 0;
volatile uint8_t key3_pressed = 0;

// 按键状态记录（用于去抖）
uint8_t key1_state = 0;
uint8_t key2_state = 0;
uint8_t key3_state = 0;

// 按键计数器（用于去抖）
uint8_t key1_counter = 0;
uint8_t key2_counter = 0;
uint8_t key3_counter = 0;

// 去抖阈值
#define DEBOUNCE_THRESHOLD 3

// 界面状态
typedef enum {
    MAIN_INTERFACE,
    SETTING_INTERFACE
} InterfaceState;

InterfaceState current_interface = MAIN_INTERFACE;

// 串口发送相关变量
uint32_t last_send_time = 0;  // 上次发送时间
#define SEND_INTERVAL 3000  // 发送间隔（毫秒）

// 报警标志
uint8_t alarm_flag = 0;

// 设置项
typedef enum {
    SET_SOIL,
    SET_LIGHT,
    SET_TEMP,
    SET_HUM,
    SET_EXIT
} SettingItem;

SettingItem current_setting = SET_SOIL;

// 读取Flash中的阈值
void ReadThresholdsFromFlash(void)
{
    Thresholds *flash_data = (Thresholds*)FLASH_USER_START_ADDR;
    
    // 检查Flash数据是否有效（简单校验）
    if (flash_data->soil_threshold <= 5000 && flash_data->light_threshold <= 5000 &&
        flash_data->temp_threshold <= 30 && flash_data->hum_threshold <= 100)
    {
        thresholds = *flash_data;
    }
    else
    {
        // Flash数据无效，使用默认值
        thresholds.soil_threshold = 2500;
        thresholds.light_threshold = 2500;
        thresholds.temp_threshold = 25;
        thresholds.hum_threshold = 50;
    }
}

// 保存阈值到Flash
void SaveThresholdsToFlash(void)
{
    HAL_FLASH_Unlock();
    
    // 擦除最后一页
    FLASH_EraseInitTypeDef erase_init;
    erase_init.TypeErase = FLASH_TYPEERASE_PAGES;
    erase_init.PageAddress = FLASH_USER_START_ADDR;
    erase_init.NbPages = 1;
    
    uint32_t page_error = 0;
    if (HAL_FLASHEx_Erase(&erase_init, &page_error) != HAL_OK)
    {
        // 擦除失败，直接返回
        HAL_FLASH_Lock();
        return;
    }
    
    // 写入数据（使用半字编程，STM32F103的FLASH编程单位是16位）
    uint16_t *data = (uint16_t*)&thresholds;
    for (uint8_t i = 0; i < sizeof(Thresholds) / sizeof(uint16_t); i++)
    {
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, FLASH_USER_START_ADDR + i * 2, data[i]) != HAL_OK)
        {
            // 写入失败，直接返回
            HAL_FLASH_Lock();
            return;
        }
    }
    
    HAL_FLASH_Lock();
}

// 显示设置界面
void ShowSettingInterface(void)
{
    OLED_Clear();
    
    char buffer[32];
    
    // 显示当前设置项
    switch (current_setting)
    {
        case SET_SOIL:
            sprintf(buffer, "* Soil: %d", thresholds.soil_threshold);
            break;
        case SET_LIGHT:
            sprintf(buffer, "* Light: %d", thresholds.light_threshold);
            break;
        case SET_TEMP:
            sprintf(buffer, "* Temp: %dC", thresholds.temp_threshold);
            break;
        case SET_HUM:
            sprintf(buffer, "* Hum: %d%%", thresholds.hum_threshold);
            break;
        case SET_EXIT:
            sprintf(buffer, "* Exit");
            break;
    }
    OLED_ShowString(0, 0, (uint8_t*)buffer, 8, 1);
    
    // 显示其他设置项
    switch (current_setting)
    {
        case SET_SOIL:
            sprintf(buffer, "  Light: %d", thresholds.light_threshold);
            OLED_ShowString(0, 8, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Temp: %dC", thresholds.temp_threshold);
            OLED_ShowString(0, 16, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Hum: %d%%", thresholds.hum_threshold);
            OLED_ShowString(0, 24, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Exit");
            OLED_ShowString(0, 32, (uint8_t*)buffer, 8, 1);
            break;
        case SET_LIGHT:
            sprintf(buffer, "  Soil: %d", thresholds.soil_threshold);
            OLED_ShowString(0, 8, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Temp: %dC", thresholds.temp_threshold);
            OLED_ShowString(0, 16, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Hum: %d%%", thresholds.hum_threshold);
            OLED_ShowString(0, 24, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Exit");
            OLED_ShowString(0, 32, (uint8_t*)buffer, 8, 1);
            break;
        case SET_TEMP:
            sprintf(buffer, "  Soil: %d", thresholds.soil_threshold);
            OLED_ShowString(0, 8, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Light: %d", thresholds.light_threshold);
            OLED_ShowString(0, 16, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Hum: %d%%", thresholds.hum_threshold);
            OLED_ShowString(0, 24, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Exit");
            OLED_ShowString(0, 32, (uint8_t*)buffer, 8, 1);
            break;
        case SET_HUM:
            sprintf(buffer, "  Soil: %d", thresholds.soil_threshold);
            OLED_ShowString(0, 8, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Light: %d", thresholds.light_threshold);
            OLED_ShowString(0, 16, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Temp: %dC", thresholds.temp_threshold);
            OLED_ShowString(0, 24, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Exit");
            OLED_ShowString(0, 32, (uint8_t*)buffer, 8, 1);
            break;
        case SET_EXIT:
            sprintf(buffer, "  Soil: %d", thresholds.soil_threshold);
            OLED_ShowString(0, 8, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Light: %d", thresholds.light_threshold);
            OLED_ShowString(0, 16, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Temp: %dC", thresholds.temp_threshold);
            OLED_ShowString(0, 24, (uint8_t*)buffer, 8, 1);
            sprintf(buffer, "  Hum: %d%%", thresholds.hum_threshold);
            OLED_ShowString(0, 32, (uint8_t*)buffer, 8, 1);
            break;
    }
    
    OLED_Refresh();
}

// 处理设置界面的按键
void HandleSettingKeys(void)
{
    if (key1_pressed)
    {
        key1_pressed = 0;
        // 切换设置项
        current_setting = (SettingItem)((current_setting + 1) % (SET_EXIT + 1));
        ShowSettingInterface();
    }
    
    if (key2_pressed)
    {
        key2_pressed = 0;
        // 增加当前设置项的值
        switch (current_setting)
        {
            case SET_SOIL:
                if (thresholds.soil_threshold < 5000)
                    thresholds.soil_threshold += 500;
                break;
            case SET_LIGHT:
                if (thresholds.light_threshold < 5000)
                    thresholds.light_threshold += 500;
                break;
            case SET_TEMP:
                if (thresholds.temp_threshold < 30)
                    thresholds.temp_threshold += 1;
                break;
            case SET_HUM:
                if (thresholds.hum_threshold < 100)
                    thresholds.hum_threshold += 10;
                break;
            case SET_EXIT:
                // 保存设置并返回主界面
                SaveThresholdsToFlash();
                current_interface = MAIN_INTERFACE;
                return;
        }
        ShowSettingInterface();
    }
    
    if (key3_pressed)
    {
        key3_pressed = 0;
        // 减少当前设置项的值
        switch (current_setting)
        {
            case SET_SOIL:
                if (thresholds.soil_threshold > 0)
                    thresholds.soil_threshold -= 500;
                break;
            case SET_LIGHT:
                if (thresholds.light_threshold > 0)
                    thresholds.light_threshold -= 500;
                break;
            case SET_TEMP:
                if (thresholds.temp_threshold > 0)
                    thresholds.temp_threshold -= 1;
                break;
            case SET_HUM:
                if (thresholds.hum_threshold > 0)
                    thresholds.hum_threshold -= 10;
                break;
            case SET_EXIT:
                // 保存设置并返回主界面
                SaveThresholdsToFlash();
                current_interface = MAIN_INTERFACE;
                return;
        }
        ShowSettingInterface();
    }
}

// 外部中断回调函数
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    // 外部中断只用于唤醒，实际的按键检测在主循环中进行
    // 这样可以避免中断嵌套和抖动问题
}

// 发送传感器数据到蓝牙
void SendDataToBluetooth(uint16_t soil_moisture, uint16_t light_value, uint8_t temperature, uint8_t humidity)
{
    char buffer[64];
    sprintf(buffer, "Soil:%d,Light:%d,Temp:%d,Hum:%d\r\n", soil_moisture, light_value, temperature, humidity);
    HAL_UART_Transmit(&huart2, (uint8_t*)buffer, strlen(buffer), 100);
}

// 发送报警信息
void SendAlarmMessage(const char* alarm_type)
{
    char buffer[64];
    sprintf(buffer, "ALARM:%s\r\n", alarm_type);
    HAL_UART_Transmit(&huart2, (uint8_t*)buffer, strlen(buffer), 100);
}

// 按键检测函数（带去抖）
void CheckKeys(void)
{
    // 读取按键状态
    uint8_t key1_current = HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin);
    uint8_t key2_current = HAL_GPIO_ReadPin(KEY2_GPIO_Port, KEY2_Pin);
    uint8_t key3_current = HAL_GPIO_ReadPin(KEY3_GPIO_Port, KEY3_Pin);
    
    // 处理KEY1
    if (key1_current != key1_state)
    {
        key1_counter++;
        if (key1_counter >= DEBOUNCE_THRESHOLD)
        {
            key1_state = key1_current;
            key1_counter = 0;
            // 按键按下（下降沿）
            if (key1_state == GPIO_PIN_RESET)
            {
                key1_pressed = 1;
            }
        }
    }
    else
    {
        key1_counter = 0;
    }
    
    // 处理KEY2
    if (key2_current != key2_state)
    {
        key2_counter++;
        if (key2_counter >= DEBOUNCE_THRESHOLD)
        {
            key2_state = key2_current;
            key2_counter = 0;
            // 按键释放（上升沿）
            if (key2_state == GPIO_PIN_SET)
            {
                key2_pressed = 1;
            }
        }
    }
    else
    {
        key2_counter = 0;
    }
    
    // 处理KEY3
    if (key3_current != key3_state)
    {
        key3_counter++;
        if (key3_counter >= DEBOUNCE_THRESHOLD)
        {
            key3_state = key3_current;
            key3_counter = 0;
            // 按键按下（下降沿）
            if (key3_state == GPIO_PIN_RESET)
            {
                key3_pressed = 1;
            }
        }
    }
    else
    {
        key3_counter = 0;
    }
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
  MX_ADC1_Init();
  MX_ADC2_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */
  OLED_Init();
  // 读取Flash中的阈值
  ReadThresholdsFromFlash();
  OLED_ShowString(0,0,(uint8_t*)"hello",8,1);
  OLED_Refresh();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    // 检测按键状态（带去抖）
    CheckKeys();
    
    if (current_interface == MAIN_INTERFACE)
    {
        // 检查KEY1是否按下，进入设置界面
        if (key1_pressed)
        {
            key1_pressed = 0;
            current_interface = SETTING_INTERFACE;
            current_setting = SET_SOIL;
            ShowSettingInterface();
        }
        else
        {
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
            
            // 检查是否达到阈值，发送报警信息
            if (soil_moisture > thresholds.soil_threshold)
            {
                SendAlarmMessage("Soil Moisture High");
                alarm_flag = 1;
            }
            if (light_value > thresholds.light_threshold)
            {
                SendAlarmMessage("Light Intensity High");
                alarm_flag = 1;
            }
            if (temperature > thresholds.temp_threshold)
            {
                SendAlarmMessage("Temperature High");
                alarm_flag = 1;
            }
            if (humidity > thresholds.hum_threshold)
            {
                SendAlarmMessage("Humidity High");
                alarm_flag = 1;
            }
            
            // 每3秒发送数据到蓝牙
            if (HAL_GetTick() - last_send_time >= SEND_INTERVAL)
            {
                SendDataToBluetooth(soil_moisture, light_value, temperature, humidity);
                last_send_time = HAL_GetTick();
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
            
            // 延时1秒，期间检测按键状态
            for (uint16_t i = 0; i < 10; i++)
            {
                HAL_Delay(100);
                CheckKeys();
                if (key1_pressed)
                {
                    key1_pressed = 0;
                    current_interface = SETTING_INTERFACE;
                    current_setting = SET_SOIL;
                    ShowSettingInterface();
                    break;
                }
            }
        }
    }
    else if (current_interface == SETTING_INTERFACE)
    {
        // 处理设置界面的按键
        HandleSettingKeys();
        // 短延时，避免按键抖动
        HAL_Delay(50);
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
