#include <stdint.h>
#include "inc/tm4c123gh6pm.h"

/* 函数声明 */
static void SysTick_Init(void);
static void DelayMs(uint32_t ms);

int main(void)
{
    uint8_t ledOn = 0;   // LED状态：0灭 1亮

    /* 初始化SysTick，产生1ms时间基准 */
    SysTick_Init();

    /* 开启Port F时钟 */
    SYSCTL_RCGCGPIO_R |= SYSCTL_RCGCGPIO_R5;

    /* 等待Port F准备完成 */
    while((SYSCTL_PRGPIO_R & SYSCTL_PRGPIO_R5) == 0)
    {
    }

    /* PF0默认锁定，需要先解锁 */
    GPIO_PORTF_LOCK_R = GPIO_LOCK_KEY;
    GPIO_PORTF_CR_R |= 0x01;

    /* PF1 -> LED输出 */
    GPIO_PORTF_DIR_R |= 0x02;

    /* PF0 -> 按键输入 */
    GPIO_PORTF_DIR_R &= ~0x01;

    /* 开启PF0、PF1数字功能 */
    GPIO_PORTF_DEN_R |= 0x03;

    /* PF0开启上拉电阻 */
    GPIO_PORTF_PUR_R |= 0x01;

    /* 初始关闭LED */
    GPIO_PORTF_DATA_R &= ~0x02;

    while(1)
    {
        /* SW2低电平有效 */
        if((GPIO_PORTF_DATA_R & 0x01) == 0)
        {
            /* 长按1秒 */
            DelayMs(1000);

            /* 再次确认按键仍被按下 */
            if((GPIO_PORTF_DATA_R & 0x01) == 0)
            {
                /* 切换LED状态 */
                ledOn ^= 1U;

                if(ledOn)
                {
                    /* 点亮红灯(PF1) */
                    GPIO_PORTF_DATA_R =
                        (GPIO_PORTF_DATA_R & ~0x0E) | 0x02;
                }
                else
                {
                    /* 熄灭红灯 */
                    GPIO_PORTF_DATA_R &= ~0x02;
                }

                /* 等待按键松开，防止重复触发 */
                while((GPIO_PORTF_DATA_R & 0x01) == 0)
                {
                }
            }
        }
    }
}

/* SysTick初始化：16MHz时钟下1ms定时 */
static void SysTick_Init(void)
{
    NVIC_ST_CTRL_R = 0;             // 关闭SysTick
    NVIC_ST_RELOAD_R = 16000 - 1;  // 1ms重装值
    NVIC_ST_CURRENT_R = 0;         // 清空当前计数
    NVIC_ST_CTRL_R =
        NVIC_ST_CTRL_CLK_SRC |
        NVIC_ST_CTRL_ENABLE;       // 开启SysTick
}

/* 毫秒延时函数 */
static void DelayMs(uint32_t ms)
{
    uint32_t i;

    for(i = 0; i < ms; i++)
    {
        /* 等待计数到0 */
        while((NVIC_ST_CTRL_R & NVIC_ST_CTRL_COUNT) == 0)
        {
        }
    }
}