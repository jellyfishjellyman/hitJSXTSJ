#include <stdbool.h>
#include <stdint.h>
#include "inc/hw_ints.h"
#include "inc/hw_memmap.h"
#include "driverlib/gpio.h"
#include "driverlib/interrupt.h"
#include "driverlib/pin_map.h"
#include "driverlib/pwm.h"
#include "driverlib/sysctl.h"
#include "driverlib/uart.h"
#include "utils/uartstdio.h"

#define PWM_LOAD_VALUE          63999
#define PWM_MIN_MATCH           63
#define PWM_MAX_MATCH           47999
#define PWM_MATCH_STEP          64

#define PWM_PERIPH              SYSCTL_PERIPH_PWM1
#define PWM_BASE_ADDR           PWM1_BASE
#define PWM_GENERATOR           PWM_GEN_3
#define PWM_GEN_INT             PWM_INT_GEN_3
#define PWM_OUTPUT_BIT          PWM_OUT_6_BIT
#define PWM_OUTPUT_NUMBER       PWM_OUT_6

#define PWM_GPIO_PERIPH         SYSCTL_PERIPH_GPIOF
#define PWM_GPIO_BASE           GPIO_PORTF_BASE
#define PWM_GPIO_PIN            GPIO_PIN_2

static uint32_t g_matchValue = PWM_MIN_MATCH;

static void
InitConsole(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOA);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOA))
    {
    }

    GPIOPinConfigure(GPIO_PA0_U0RX);
    GPIOPinConfigure(GPIO_PA1_U0TX);

    SysCtlPeripheralEnable(SYSCTL_PERIPH_UART0);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_UART0))
    {
    }

    UARTClockSourceSet(UART0_BASE, UART_CLOCK_PIOSC);
    GPIOPinTypeUART(GPIO_PORTA_BASE, GPIO_PIN_0 | GPIO_PIN_1);
    UARTStdioConfig(0, 115200, 16000000);
}

static void
PrintRunningDots(void)
{
    UARTprintf(". ");
    SysCtlDelay(SysCtlClockGet() / 3);
    UARTprintf(". ");
    SysCtlDelay(SysCtlClockGet() / 3);
    UARTprintf(". ");
    SysCtlDelay(SysCtlClockGet() / 3);
    UARTprintf(". ");
    SysCtlDelay(SysCtlClockGet() / 3);
    UARTprintf(". ");
    SysCtlDelay(SysCtlClockGet() / 3);
    UARTprintf("\b\b\b\b\b\b\b\b\b\b");
    UARTprintf("          ");
    UARTprintf("\b\b\b\b\b\b\b\b\b\b");
    SysCtlDelay(SysCtlClockGet() / 3);
}

static void
ConfigureSystemClock(void)
{
    SysCtlClockSet(SYSCTL_SYSDIV_1 | SYSCTL_USE_OSC | SYSCTL_XTAL_16MHZ |
                   SYSCTL_OSC_MAIN);
    SysCtlPWMClockSet(SYSCTL_PWMDIV_1);
}

static void
ConfigurePWM(void)
{
    SysCtlPeripheralEnable(PWM_PERIPH);
    SysCtlPeripheralEnable(PWM_GPIO_PERIPH);
    while(!SysCtlPeripheralReady(PWM_PERIPH) ||
          !SysCtlPeripheralReady(PWM_GPIO_PERIPH))
    {
    }

    GPIOPinConfigure(GPIO_PF2_M1PWM6);
    GPIOPinTypePWM(PWM_GPIO_BASE, PWM_GPIO_PIN);

    PWMGenConfigure(PWM_BASE_ADDR, PWM_GENERATOR,
                    PWM_GEN_MODE_DOWN | PWM_GEN_MODE_NO_SYNC);
    PWMGenPeriodSet(PWM_BASE_ADDR, PWM_GENERATOR, PWM_LOAD_VALUE);
    PWMPulseWidthSet(PWM_BASE_ADDR, PWM_OUTPUT_NUMBER, g_matchValue + 1);

    PWMGenIntTrigEnable(PWM_BASE_ADDR, PWM_GENERATOR, PWM_INT_CNT_LOAD);//允许 PWM1 Generator 3 在计数器 LOAD 事件时产生中断请求
    PWMIntEnable(PWM_BASE_ADDR, PWM_GEN_INT);//打开 PWM1 模块中 Generator 3 的中断通道
    IntEnable(INT_PWM1_3);//在 NVIC 中打开 PWM1 Generator 3 这个中断号
    IntMasterEnable();

    PWMOutputState(PWM_BASE_ADDR, PWM_OUTPUT_BIT, true);
    PWMGenEnable(PWM_BASE_ADDR, PWM_GENERATOR);
}

void
PWM1Gen3IntHandler(void)
{
    PWMGenIntClear(PWM_BASE_ADDR, PWM_GENERATOR, PWM_INT_CNT_LOAD);

    g_matchValue += PWM_MATCH_STEP;
    if(g_matchValue > PWM_MAX_MATCH)
    {
        g_matchValue = PWM_MIN_MATCH;
    }

    PWMPulseWidthSet(PWM_BASE_ADDR, PWM_OUTPUT_NUMBER, g_matchValue + 1);
}

int
main(void)
{
    ConfigureSystemClock();
    InitConsole();
    ConfigurePWM();

    UARTprintf("\r\nExperiment 4: PWM reload interrupt\r\n");
    UARTprintf("PF2/M1PWM6 outputs 250 Hz PWM.\r\n");
    UARTprintf("Duty cycle changes from about 0.1%% to 75%% in the reload ISR.\r\n");
    UARTprintf("Generating PWM on PF2 -> ");

    while(1)
    {
        PrintRunningDots();
    }
}
