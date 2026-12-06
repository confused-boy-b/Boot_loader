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
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "boot_loader.h"
#include <stdio.h>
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
//接收到的数据总长度
extern uint32_t all_rx_len;
//缓冲数组
extern uint8_t rx_buffer[BUFFER_SIZE];
//擦除标志位数组
extern uint8_t erasure_flag[64-16];
//写入偏移量
extern uint32_t flash_write_offset;
extern volatile uint32_t last_rx_tick;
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
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  boot_loader_init();

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /*擦除数据并把接收的数据写入到FLASH中*/
    //循环遍历擦除标志数组
    for(uint16_t i=0;i<APP_PAGE_COUNT;i++)
    {
      //擦除标志为1，说明这一页需要擦除
      if(erasure_flag[i]==1)
      {
        //页错误
        uint32_t PageError = 0;
        //Flash结构体
        FLASH_EraseInitTypeDef EraseInitStruct;
        //擦除类型：页擦除
        EraseInitStruct.TypeErase = FLASH_TYPEERASE_PAGES;
        //flash块，这个芯片中只有这一块
        EraseInitStruct.Banks = FLASH_BANK_1;
        //页起始地址
        EraseInitStruct.PageAddress = FLASH_APP_START_ADDR+i*page_size;
        //擦除页数
        EraseInitStruct.NbPages = 1;
        //对FLASH进行解锁                 
        HAL_FLASH_Unlock();
        //擦除FLASH
        HAL_FLASHEx_Erase(&EraseInitStruct, &PageError);
        //重新加锁
        HAL_FLASH_Lock();
        erasure_flag[i]=2;
        
      }
      /*擦除标志为2，说明要写入的页已经完成了擦除，现在需要对这一页写上数据*/
      //由于一次传入的字节数未必是一整页，所以需要标志位为2来表示这页需要持续写入
      if(erasure_flag[i]==2)
      {
        //这一页的起始写入地址偏移
        static uint16_t start=0;
        //这一次写入数据的大小
        uint16_t size=flash_write_offset-i*page_size;
        //如果写入的数据大于一页，则只写入一页
        if (size > page_size) size = page_size;
        //页i在缓冲区中的起始位置，前半部分就是0，后半部分就是1024
        uint16_t base=(uint16_t)((i * page_size) % BUFFER_SIZE);
        //对FLASH进行解锁                 
        HAL_FLASH_Unlock();
        //写入数据
        uint16_t j;
        //这个循环只处理半字，单独一个字节就等下一次数据合成半字或超时加到后面
        for(j=start;(j+1)<size;j+=2)
        {
          //写入数据的地址
          //FLASH_APP_START_ADDR+i*page_size是第i页的起始地址
          //j是当前写入的字节偏移量
          uint32_t flash_addr = FLASH_APP_START_ADDR+i*page_size+j;
          //小端写入，低字节在前
          uint16_t data = (uint16_t)(rx_buffer[base + j] | (rx_buffer[base + j+1] << 8));
          //写入数据
          HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, flash_addr, data);
          
        }
        //更新起始位置为本次写入的结束位置
        start=j;
        //判断是否超时，并且本次写入的数据大小为1，说明接收的只剩一个字节，把这个字节补上去
        if((HAL_GetTick()-last_rx_tick)>=RX_IDLE_TIMEOUT_MS)
        {
          if(size-start==1)
          {
            uint16_t data = (uint16_t)(rx_buffer[base + start] | 0xFF00);
            uint32_t flash_addr = FLASH_APP_START_ADDR+i*page_size+start;
            HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,flash_addr, data);
            start = size;
          }
          if(size==start)
          {
            //超时并且传输完跳出
            erasure_flag[i]=3;
          }
        }
        //重新加锁
        HAL_FLASH_Lock();
        //这一页写满跳出
        if(flash_write_offset>=(i+1)*page_size)
        {
          start=0;
          erasure_flag[i]=3;
        }
        
      }
    }
    //判断是否超时，并且本次写入的数据大小为1，说明接收的只剩一个字节，把这个字节补上去
    if((HAL_GetTick()-last_rx_tick)>=RX_IDLE_TIMEOUT_MS)
    {
      uint8_t all_done=1;
      for(uint16_t i=0;i<APP_PAGE_COUNT;i++)
      {
        if(erasure_flag[i]==1||erasure_flag[i]==2)
        {
          all_done=0;
          break;
        }
      }
      if(all_done==1)
      {
        printf("all_rx_len:%d\r\n",all_rx_len);
        boot_loader_jump_to_app();
      }
      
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
