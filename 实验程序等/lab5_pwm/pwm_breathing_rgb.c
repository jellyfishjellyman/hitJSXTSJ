#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "inc/hw_memmap.h"
#include "driverlib/gpio.h"
#include "driverlib/pin_map.h"
#include "driverlib/pwm.h"
#include "driverlib/sysctl.h"
#include "driverlib/uart.h"
#include "utils/uartstdio.h"

#define APP_PI                  3.1415926f
#define STEPS                   256

#define PWM_LOAD_VALUE          18740
#define PWM_MAX_PULSE_WIDTH     (PWM_LOAD_VALUE - 1)
#define PWM_HALF_LOAD           9370.0f
#define PWM_UPDATE_DELAY_MS     50
#define UART_REPORT_INTERVAL    32
#define PWM_BRIGHTNESS_LIMIT    10

#define PWM_PERIPH              SYSCTL_PERIPH_PWM1
#define PWM_BASE_ADDR           PWM1_BASE
#define PWM_GEN_RED             PWM_GEN_2
#define PWM_GEN_BLUE_GREEN      PWM_GEN_3

#define PWM_RED_OUT             PWM_OUT_5
#define PWM_BLUE_OUT            PWM_OUT_6
#define PWM_GREEN_OUT           PWM_OUT_7
#define PWM_RGB_OUT_BITS        (PWM_OUT_5_BIT | PWM_OUT_6_BIT | PWM_OUT_7_BIT)

#define RGB_GPIO_PERIPH         SYSCTL_PERIPH_GPIOF
#define RGB_GPIO_BASE           GPIO_PORTF_BASE
#define RGB_GPIO_PINS           (GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3)

volatile uint32_t ui32Index = 0;

typedef struct
{
    uint32_t ui32RedLevel;
    uint32_t ui32BlueLevel;
    uint32_t ui32GreenLevel;
} tRGBLevel;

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
DelayMs(uint32_t ms)
{
    SysCtlDelay((SysCtlClockGet() / 3000) * ms);
}

static void
ConfigureSystemClock(void)
{
    SysCtlClockSet(SYSCTL_SYSDIV_5 | SYSCTL_USE_PLL | SYSCTL_XTAL_16MHZ |
                   SYSCTL_OSC_MAIN);
    SysCtlPWMClockSet(SYSCTL_PWMDIV_1);
}

static void
ConfigureRGBPWM(void)
{
    SysCtlPeripheralEnable(PWM_PERIPH);
    SysCtlPeripheralEnable(RGB_GPIO_PERIPH);
    while(!SysCtlPeripheralReady(PWM_PERIPH) ||
          !SysCtlPeripheralReady(RGB_GPIO_PERIPH))
    {
    }

    GPIOPinConfigure(GPIO_PF1_M1PWM5);
    GPIOPinConfigure(GPIO_PF2_M1PWM6);
    GPIOPinConfigure(GPIO_PF3_M1PWM7);
    GPIOPinTypePWM(RGB_GPIO_BASE, RGB_GPIO_PINS);//// 将 PF1、PF2、PF3 配置为 PWM 输出类型

    PWMGenConfigure(PWM_BASE_ADDR, PWM_GEN_RED,
                    PWM_GEN_MODE_DOWN | PWM_GEN_MODE_NO_SYNC);//递减异步模式
    PWMGenConfigure(PWM_BASE_ADDR, PWM_GEN_BLUE_GREEN,
                    PWM_GEN_MODE_DOWN | PWM_GEN_MODE_NO_SYNC);

    PWMGenPeriodSet(PWM_BASE_ADDR, PWM_GEN_RED, PWM_LOAD_VALUE);// 设置 PWM 频率
    PWMGenPeriodSet(PWM_BASE_ADDR, PWM_GEN_BLUE_GREEN, PWM_LOAD_VALUE);

    PWMPulseWidthSet(PWM_BASE_ADDR, PWM_RED_OUT, 1);//初始脉宽
    PWMPulseWidthSet(PWM_BASE_ADDR, PWM_BLUE_OUT, 1);
    PWMPulseWidthSet(PWM_BASE_ADDR, PWM_GREEN_OUT, 1);

    PWMOutputState(PWM_BASE_ADDR, PWM_RGB_OUT_BITS, true);// 使能三个 PWM 输出通道（M1PWM5/6/7）
    PWMGenEnable(PWM_BASE_ADDR, PWM_GEN_RED);
    PWMGenEnable(PWM_BASE_ADDR, PWM_GEN_BLUE_GREEN);
}

static uint32_t
GetSineLevel(uint32_t index)
{
    float fAngle;
    uint32_t ui32Level;

    fAngle = (index % STEPS) * (2.0f * APP_PI / STEPS);
    ui32Level = (uint32_t)(PWM_HALF_LOAD * (1.0f + sinf(fAngle)));

    if(ui32Level < 1)
    {
        ui32Level = 1;
    }
    else if(ui32Level > PWM_MAX_PULSE_WIDTH)
    {
        ui32Level = PWM_MAX_PULSE_WIDTH;
    }

    ui32Level = (ui32Level * PWM_BRIGHTNESS_LIMIT) / 100;
    if(ui32Level < 1)
    {
        ui32Level = 1;
    }

    return ui32Level;
}

static uint32_t
LevelToPercent(uint32_t ui32Level)
{
    return (ui32Level * 100) / PWM_LOAD_VALUE;
}

static tRGBLevel
UpdateRGBDutyCycle(void)
{
    tRGBLevel sLevel;

    sLevel.ui32RedLevel = GetSineLevel(ui32Index);
    sLevel.ui32BlueLevel = GetSineLevel(ui32Index + (STEPS / 3));
    sLevel.ui32GreenLevel = GetSineLevel(ui32Index + ((2 * STEPS) / 3));

    PWMPulseWidthSet(PWM_BASE_ADDR, PWM_RED_OUT, sLevel.ui32RedLevel);
    PWMPulseWidthSet(PWM_BASE_ADDR, PWM_BLUE_OUT, sLevel.ui32BlueLevel);
    PWMPulseWidthSet(PWM_BASE_ADDR, PWM_GREEN_OUT, sLevel.ui32GreenLevel);

    ui32Index = (ui32Index + 1) % STEPS;

    return sLevel;
}

int
main(void)
{
    uint32_t ui32ReportDivider = 0;

    ConfigureSystemClock();
    InitConsole();
    ConfigureRGBPWM();

    UARTprintf("\r\nExperiment 5: RGB PWM breathing LED\r\n");
    UARTprintf("UART0: 115200 baud, 8 data bits, no parity, 1 stop bit.\r\n");
    UARTprintf("PF1/M1PWM5 red, PF2/M1PWM6 blue, PF3/M1PWM7 green.\r\n");
    UARTprintf("Duty cycle is updated in the main loop with sinf(), 256 steps.\r\n");
    UARTprintf("Index, Red(level/percent), Blue(level/percent), Green(level/percent)\r\n");

    while(1)
    {
        tRGBLevel sLevel = UpdateRGBDutyCycle();

        if(ui32ReportDivider == 0)
        {
            UARTprintf("%3u, R=%5u/%3u%%, B=%5u/%3u%%, G=%5u/%3u%%\r\n",
                       ui32Index,
                       sLevel.ui32RedLevel, LevelToPercent(sLevel.ui32RedLevel),
                       sLevel.ui32BlueLevel, LevelToPercent(sLevel.ui32BlueLevel),
                       sLevel.ui32GreenLevel, LevelToPercent(sLevel.ui32GreenLevel));
        }

        ui32ReportDivider = (ui32ReportDivider + 1) % UART_REPORT_INTERVAL;
        DelayMs(PWM_UPDATE_DELAY_MS);
    }
}
