#ifndef __INTERFACE_H__
#define __INTERFACE_H__
#include "main.h"
#include "usart.h"
#include "stdlib.h"
#include "string.h"
//程序写入的起始地址
//A区大小为flash总大小-16k（64-16）K  CB20字节大小
#define FLASH_APP_START_ADDR 0x08004000
//A区栈顶地址
#define APP_STACK_TOP_ADDR 0x20000000
//A区的结束地址
#define FLASH_APP_END_ADDR 0x08008000
//Flash大小
#define FLASH_SIZE 64
//boot loader大小
#define BOOT_LOADER_SIZE 16
//Flash页大小
#define page_size 1024
//A区页数
#define APP_PAGE_COUNT  (((FLASH_SIZE) - (BOOT_LOADER_SIZE)) * 1024U / (page_size))
//缓冲数组大小，为2kB
#define BUFFER_SIZE 2048
//接收空闲超时时间，单位ms
#define RX_IDLE_TIMEOUT_MS   3000U
/**
 * @brief 串口接收，写进A区
 *
 */
void boot_loader_init(void);

void boot_loader_jump_to_app(void);

#endif
