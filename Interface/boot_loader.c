#include "boot_loader.h"
uint8_t rx_buffer[BUFFER_SIZE];
//擦除位数组，n下标代表n页是否擦除。1表示需要擦除，0表示不需要擦除
uint8_t erasure_flag[APP_PAGE_COUNT]={0};
//上一次接收的位置
uint16_t last_pos = 0;
//接收数据的总长度
uint32_t all_rx_len = 0;
//写入程序的地址偏移量
uint32_t flash_write_offset = 0;
//最后一次收到数据的时刻
volatile uint32_t last_rx_tick = 0;
/*start为缓冲数组的起始位置，size为新增的数据长度*/
static uint8_t flash_check(uint16_t start, uint16_t size)
{
  const volatile uint8_t* flash_addr = (volatile uint8_t*) FLASH_APP_START_ADDR+flash_write_offset;
  //i用来遍历flash地址，idx用来遍历缓冲数组
  uint16_t idx=start;
  for(uint16_t i=0;i<size;i++)
  {
    if(rx_buffer[idx]!=flash_addr[i])
    {
      return 1;
    }
    idx++;
    //如果idx等于BUFFER_SIZE，说明已经遍历了一遍缓冲数组，需要从头开始遍历
    if (idx == BUFFER_SIZE) idx = 0;
  }
  return 0;
}
void boot_loader_init(void)
{
    //清除串口标志位避免上一次串口通信残留的状态影响本次接收，导致误触发中断或者接收异常
    //在使能串口中断之前串口标志也会被置位
    __HAL_UART_CLEAR_OREFLAG(&huart1);
    __HAL_UART_CLEAR_IDLEFLAG(&huart1);
  HAL_UARTEx_ReceiveToIdle_DMA(&huart1, (uint8_t *)rx_buffer,BUFFER_SIZE );
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
  if(huart->Instance == USART1)
  {
    //pos为DMA写到了环形缓冲区的哪个位置
    uint16_t pos   = Size % BUFFER_SIZE;
    //如果pos比上一次的位置大，说明中间没有完成一个循环；
    //如果pos小于上一次的位置说明走完了一个循环，就要用BUFFER_SIZE减去上一次的位置再加上这次写入的数量pos
    uint16_t delta = (pos >= last_pos) ? (pos - last_pos) : (BUFFER_SIZE - last_pos + pos);
    
    all_rx_len += delta;
    //检查flash是否需要擦除
    //传入上一次的位置作为数组起始地址和本次接收的长度
    //擦除位数组下标为flash_write_offset/page_size，表示当前写入的flash的第几页
    if(flash_write_offset/page_size<APP_PAGE_COUNT&&erasure_flag[flash_write_offset/page_size]==0)
    {
      erasure_flag[flash_write_offset/page_size]|=flash_check(last_pos,delta);
    }
    last_pos = pos;
    flash_write_offset += delta;
    last_rx_tick = HAL_GetTick();
      
  }
}

void boot_loader_jump_to_app(void)
{
  //把无符号类型的函数指针重命名为pFunction
  typedef void (*pFunction)(void);
  /*检查APP程序的栈顶和重启处理函数的地址是否合法*/
  //获取APP程序的栈顶，重启处理函数的地址
  uint32_t app_stack_prt=*(volatile uint32_t*)FLASH_APP_START_ADDR;
  uint32_t app_reset_handle=*(volatile uint32_t*)(FLASH_APP_START_ADDR+4);
  //判断栈顶地址和重启处理函数的地址是否合法
  if((app_stack_prt&0xFFFF0000)!=APP_STACK_TOP_ADDR)
  {
    printf("app stack top addr error\r\n");
    return;
  }
  if(app_reset_handle<FLASH_APP_START_ADDR||app_reset_handle>FLASH_APP_END_ADDR)
  {
    printf("app reset handle addr error\r\n");
    return;
  }
  //Flash加锁
  HAL_FLASH_Lock();
  /*注销Boot loader程序*/
  //关闭中断
  __disable_irq();
  //注销HAL库设置
  HAL_DeInit();
  //设置堆栈指
  __set_MSP(app_stack_prt);
  //重定向中断向量表
  SCB->VTOR=FLASH_APP_START_ADDR;

  /*跳转到A区的复位中断*/
  pFunction jump_to_app=(pFunction)app_reset_handle;
  //开启中断，避免APP中的中断用不了
  __enable_irq();
  jump_to_app();
}