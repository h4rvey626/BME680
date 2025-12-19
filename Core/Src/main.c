/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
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
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "bme68x.h"
#include "bsec_datatypes.h"
#include "bsec_interface.h"
#include "bsec_iaq.h"
#include "bsec.h"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define BME680_I2C_ADDR 0x76  // BME680 I2C地址 (SDO接地)
#define WORK_BUFFER_SIZE BSEC_MAX_PROPERTY_BLOB_SIZE

// BSEC模式配置 - 根据BME680数据表和BSEC集成指南
// 使用LP模式实现3秒检测间隔，同时支持bVOC、IAQ、CO2等所有输出
#define BSEC_MODE_SAMPLE_RATE BSEC_SAMPLE_RATE_LP    // LP模式 ≈ 3秒/次，贴近Arduino示例
#define MEASUREMENT_INTERVAL_MS 3000                 // 仅作日志节奏参考，bsec_run内部自行调度
#define BSEC_MODE_NAME "LP (Low Power)"            // 模式名称

// BSEC状态周期性保存（示例，不实际写入Flash）
#define STATE_SAVE_PERIOD (360u * 60u * 1000u) // 360分钟

// 启动加热相关定义
#define INITIAL_HEATING_CYCLES 5     // 初始加热循环次数
#define HEATING_TEMP_PROFILE_1 300   // 第一阶段加热温度
#define HEATING_TEMP_PROFILE_2 320   // 第二阶段加热温度  
#define HEATING_DURATION_PROFILE 150 // 加热持续时间(ms)

// 调试开关
#define DEBUG_ENABLED 1
#define DEBUG_DETAILED 1
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

// BME680设备结构体
struct bme68x_dev bme68x_dev;

// BSEC实例内存和工作缓冲区
static uint8_t work_buffer[BSEC_MAX_WORKBUFFER_SIZE];
static bsec_sensor_configuration_t requested_virtual_sensors[BSEC_NUMBER_OUTPUTS];
static bsec_sensor_configuration_t required_sensor_settings[BSEC_MAX_PHYSICAL_SENSOR];
static bsec_input_t bsec_inputs[BSEC_MAX_PHYSICAL_SENSOR];
static bsec_output_t bsec_outputs[BSEC_NUMBER_OUTPUTS];

// 传感器状态变量
static uint8_t n_requested_virtual_sensors = 0;
static uint8_t n_required_sensor_settings = BSEC_MAX_PHYSICAL_SENSOR;
static uint8_t n_bsec_inputs = 0;
static uint8_t n_bsec_outputs = BSEC_NUMBER_OUTPUTS;
static int64_t timestamp_ns = 0;
static uint32_t measurement_count = 0;
static uint8_t bsec_initialized = 0;

// BSEC状态缓存（示例）
static uint8_t bsecState[BSEC_MAX_STATE_BLOB_SIZE] = {0};
static uint16_t stateUpdateCounter = 0;

// UART输出缓冲区
static char uart_buffer[512];

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

// UART调试输出函数
void uart_printf(const char *format, ...);
void debug_print(const char *format, ...);

// DWT计时器初始化（精确延时）已由适配层延时替代，如需可在其它文件实现

// 适配层简化：状态检查/更新与打印
static void checkIaqSensorStatus(void);
static void updateState(void);
static void print_bsec_outputs(uint32_t tick_ms);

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
  MX_DMA_Init();
  MX_I2C1_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */

  // 可选：如需微秒级DWT延时，可在其它文件启用；适配层已内置兜底延时
  
  // 系统启动信息
  uart_printf("\r\n=== BME680 + BSEC 传感器系统启动 ===\r\n");
  uart_printf("固件版本: V1.0\r\n");
  uart_printf("MCU: STM32F411CEU6\r\n");
  uart_printf("传感器: BME680 (I2C地址: 0x%02X)\r\n", BME680_I2C_ADDR);
  uart_printf("工作模式: %s (%.3f Hz)\r\n", BSEC_MODE_NAME, BSEC_MODE_SAMPLE_RATE);
  uart_printf("=====================================\r\n\r\n");

  // 跳过I2C扫描与低层通讯自检，bsec_init_i2c 会在初始化阶段完成底层连通性验证
  
  // 使用BSEC适配层进行更简洁的初始化（Arduino示例风格）
  uart_printf("步骤1: 通过适配层初始化BSEC+BME68x...\r\n");
  if (bsec_init_i2c(&hi2c1, BME680_I2C_ADDR) != BME68X_OK) {
      uart_printf("错误: bsec_init_i2c 失败！\r\n");
      Error_Handler();
  }
  bsec_lib_get_version();
  uart_printf("BSEC版本: %d.%d.%d.%d\r\n", bsec.version.major, bsec.version.minor, bsec.version.major_bugfix, bsec.version.minor_bugfix);
  
  // 设置BSEC配置（IAQ通用配置）
  bsec_set_config(bsec_config_iaq);
  checkIaqSensorStatus();
  
  // 可选：加载上次状态（此处示例不从非易失存储读取，仅保持默认）
  // 如需加载，请调用 bsec_set_state_blob(bsecState)
  uart_printf("跳过状态恢复，使用默认学习状态\r\n");
  
  // 订阅输出（LP 3s 模式，参考Arduino）
  bsec_virtual_sensor_t sensorList[] = {
    BSEC_OUTPUT_IAQ,
    BSEC_OUTPUT_STATIC_IAQ,
    BSEC_OUTPUT_CO2_EQUIVALENT,
    BSEC_OUTPUT_BREATH_VOC_EQUIVALENT,
    BSEC_OUTPUT_RAW_TEMPERATURE,
    BSEC_OUTPUT_RAW_PRESSURE,
    BSEC_OUTPUT_RAW_HUMIDITY,
    BSEC_OUTPUT_RAW_GAS,
    BSEC_OUTPUT_STABILIZATION_STATUS,
    BSEC_OUTPUT_RUN_IN_STATUS,
    BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE,
    BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY,
    BSEC_OUTPUT_GAS_PERCENTAGE
  };
  bsec_update_subscription_simple(sensorList, sizeof(sensorList)/sizeof(sensorList[0]), BSEC_MODE_SAMPLE_RATE);
  checkIaqSensorStatus();
  
  uart_printf("系统初始化完成，开始数据采集...\r\n");
  uart_printf("=========================================\r\n\r\n");

  /* USER CODE END 2 */

  /* Infinite loop */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    // 通过bsec_run由库决定采样时刻；返回true表示有新数据
    uint32_t tick_ms = HAL_GetTick();
    if (bsec_run()) {
        print_bsec_outputs(tick_ms);
        updateState();
        checkIaqSensorStatus();
    }
  }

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
  RCC_OscInitStruct.PLL.PLLM = 12;
  RCC_OscInitStruct.PLL.PLLN = 96;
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

/**
 * @brief DWT计时器初始化，用于精确微秒级延时
 */
void dwt_init(void) {
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/* 旧的微秒延时已不再需要，bsec适配层内部提供 bsec_delay_us() */

/**
 * @brief UART格式化输出函数
 */
void uart_printf(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(uart_buffer, sizeof(uart_buffer), format, args);
    va_end(args);

    HAL_UART_Transmit(&huart1, (uint8_t*)uart_buffer, strlen(uart_buffer), 100);
}

/**
 * @brief 调试信息输出函数（可通过宏控制）
 */
void debug_print(const char *format, ...) {
#if DEBUG_ENABLED
    va_list args;
    va_start(args, format);
    vsnprintf(uart_buffer, sizeof(uart_buffer), format, args);
    va_end(args);

    // 添加调试前缀
    char debug_buffer[512 + 20];
    snprintf(debug_buffer, sizeof(debug_buffer), "[DEBUG] %s", uart_buffer);
    
    HAL_UART_Transmit(&huart1, (uint8_t*)debug_buffer, strlen(debug_buffer), 100);
#endif
}


/* 旧的 I2C 读写适配已由 bsec 适配层处理 */

/* 旧的 I2C 写接口移除 */

/**
 * @brief I2C设备扫描函数
 */
/* I2C扫描函数仅用于调试，已从主流程移除，必要时可在单独调试文件实现 */

/**
 * @brief 测试BME680通讯
 */
/* 旧的通讯自检函数移除 */

/**
 * @brief 获取纳秒级时间戳
 */
/* 旧的纳秒时间戳转换函数移除，适配层内部使用64位ms扩展 */

/**
 * @brief BME680传感器初始化（步骤1 - 按照BSEC集成指南）
 */
/* 旧的直接BME68x初始化流程移除，改用适配层 bsec_init_i2c */

/**
 * @brief BSEC库初始化（步骤2 - 按照BSEC集成指南）
 */
/* 旧的BSEC初始化流程移除，改用适配层 bsec_init_* */

/**
 * @brief 保存BSEC状态（可选功能）
 */
/* 状态序列化示例函数移除，实际持久化在 updateState TODO 中处理 */

/**
 * @brief 配置BSEC为LP模式（步骤3 - 订阅虚拟传感器）
 */
/* 旧的订阅配置流程移除，改用 bsec_update_subscription_simple */

/**
 * @brief 执行初始加热程序
 */
/* 旧的预热循环移除 */

/**
 * @brief LP模式测量循环
 */
/* 旧的LP测量循环移除，主循环改用 bsec_run() */

/**
 * @brief 处理传感器数据并通过BSEC处理
 */
/* 旧的数据处理接口移除，改为 bsec_run() 输出 bsec 成员 */

/**
 * @brief 显示传感器结果（易读文本格式）
 */
/* 旧的结果打印函数移除，改用 print_bsec_outputs() 简洁打印 */

/* USER CODE END 4 */

static void checkIaqSensorStatus(void)
{
    if (bsec.bsecStatus != BSEC_OK) {
        if (bsec.bsecStatus < BSEC_OK) {
            uart_printf("BSEC error: %d\r\n", bsec.bsecStatus);
        } else {
            uart_printf("BSEC warn: %d\r\n", bsec.bsecStatus);
        }
    }
    if (bsec.bme68xStatus != BME68X_OK) {
        if (bsec.bme68xStatus < BME68X_OK) {
            uart_printf("BME68x error: %d\r\n", bsec.bme68xStatus);
        } else {
            uart_printf("BME68x warn: %d\r\n", bsec.bme68xStatus);
        }
    }
}

static void updateState(void)
{
    bool doUpdate = false;
    if (stateUpdateCounter == 0) {
        if (bsec.iaqAccuracy >= 3) { doUpdate = true; stateUpdateCounter++; }
    } else {
        if ((uint32_t)HAL_GetTick() > (stateUpdateCounter * STATE_SAVE_PERIOD)) { doUpdate = true; stateUpdateCounter++; }
    }
    if (doUpdate) {
  bsec_get_state_blob(bsecState);
        uart_printf("[BSEC] state updated (counter=%u)\r\n", stateUpdateCounter);
        // TODO: 将bsecState存至Flash/EEPROM
    }
}

static void print_bsec_outputs(uint32_t tick_ms)
{
    uart_printf("[%lu ms] IAQ=%.0f (acc=%u), sIAQ=%.0f (acc=%u), CO2eq=%.0f (acc=%u), bVOC=%.2f (acc=%u), T=%.2fC, RH=%.2f%%, P=%.2f hPa, Gas=%.0f Ohm, Gas%%=%.2f (acc=%u)\r\n",
        tick_ms,
        bsec.iaq, bsec.iaqAccuracy,
        bsec.staticIaq, bsec.staticIaqAccuracy,
        bsec.co2Equivalent, bsec.co2Accuracy,
        bsec.breathVocEquivalent, bsec.breathVocAccuracy,
        (bsec.temperature != 0.0f ? bsec.temperature : bsec.rawTemperature),
        (bsec.humidity    != 0.0f ? bsec.humidity    : bsec.rawHumidity),
        bsec.pressure / 100.0f,
        bsec.gasResistance,
        bsec.gasPercentage, bsec.gasPercentageAccuracy);
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  uart_printf("CRITICAL ERROR: System error, entering error handler\r\n");
  __disable_irq();
  while (1)
  {
    // 错误指示 - 可以添加LED闪烁等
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
  uart_printf("断言失败: 文件 %s, 行号 %d\r\n", file, line);
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
