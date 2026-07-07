#include <stdbool.h>
#include <stdint.h>
#include "inc/hw_gpio.h"
#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "driverlib/gpio.h"
#include "driverlib/pin_map.h"
#include "driverlib/pwm.h"
#include "driverlib/sysctl.h"
#include "driverlib/uart.h"
#include "utils/uartstdio.h"

#define PWM_FREQUENCY_HZ        100
#define PWM_CLOCK_DIVIDER       64
#define PWM_DUTY_PERCENT        25

#define PWM_PERIPH              SYSCTL_PERIPH_PWM1
#define PWM_BASE_ADDR           PWM1_BASE
#define PWM_GENERATOR           PWM_GEN_3
#define PWM_OUTPUT_BIT          PWM_OUT_6_BIT
#define PWM_OUTPUT_NUMBER       PWM_OUT_6

#define PWM_GPIO_PERIPH         SYSCTL_PERIPH_GPIOF
#define PWM_GPIO_BASE           GPIO_PORTF_BASE
#define PWM_GPIO_PIN            GPIO_PIN_2

#define SW1_PIN                 GPIO_PIN_4
#define SW2_PIN                 GPIO_PIN_0

static uint32_t g_pwmPeriod;
static bool g_outputEnabled = true;
static bool g_outputInverted = false;

static void
SetPWMOutputEnabled(bool enabled)
{
    g_outputEnabled = enabled;

    if(enabled)
    {
        GPIOPinConfigure(GPIO_PF2_M1PWM6);
        GPIOPinTypePWM(PWM_GPIO_BASE, PWM_GPIO_PIN);
        PWMOutputInvert(PWM_BASE_ADDR, PWM_OUTPUT_BIT, g_outputInverted);
        PWMOutputState(PWM_BASE_ADDR, PWM_OUTPUT_BIT, true);
    }
    else
    {
        PWMOutputState(PWM_BASE_ADDR, PWM_OUTPUT_BIT, false);
        GPIOPinTypeGPIOOutput(PWM_GPIO_BASE, PWM_GPIO_PIN);
        GPIOPinWrite(PWM_GPIO_BASE, PWM_GPIO_PIN, 0);
    }
}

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
UnlockPF0(void)
{
    HWREG(GPIO_PORTF_BASE + GPIO_O_LOCK) = GPIO_LOCK_KEY;
    HWREG(GPIO_PORTF_BASE + GPIO_O_CR) |= GPIO_PIN_0;
    HWREG(GPIO_PORTF_BASE + GPIO_O_LOCK) = 0;
}

static void
ConfigureSystemClock(void)
{
    SysCtlClockSet(SYSCTL_SYSDIV_5 | SYSCTL_USE_PLL | SYSCTL_XTAL_16MHZ |
                   SYSCTL_OSC_MAIN);
    SysCtlPWMClockSet(SYSCTL_PWMDIV_64);
}

static void
ConfigureButtons(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF))
    {
    }

    UnlockPF0();
    GPIOPinTypeGPIOInput(GPIO_PORTF_BASE, SW1_PIN | SW2_PIN);
    GPIOPadConfigSet(GPIO_PORTF_BASE, SW1_PIN | SW2_PIN, GPIO_STRENGTH_2MA,
                     GPIO_PIN_TYPE_STD_WPU);
}

static void
ConfigurePWM(void)
{
    uint32_t pwmClock;
    uint32_t pulseWidth;

    SysCtlPeripheralEnable(PWM_PERIPH);
    SysCtlPeripheralEnable(PWM_GPIO_PERIPH);
    while(!SysCtlPeripheralReady(PWM_PERIPH) ||
          !SysCtlPeripheralReady(PWM_GPIO_PERIPH))
    {
    }

    GPIOPinConfigure(GPIO_PF2_M1PWM6);
    GPIOPinTypePWM(PWM_GPIO_BASE, PWM_GPIO_PIN);

    pwmClock = SysCtlClockGet() / PWM_CLOCK_DIVIDER;
    g_pwmPeriod = (pwmClock / PWM_FREQUENCY_HZ) - 1;
    pulseWidth = ((g_pwmPeriod + 1) * PWM_DUTY_PERCENT) / 100;

    PWMGenConfigure(PWM_BASE_ADDR, PWM_GENERATOR,
                    PWM_GEN_MODE_UP_DOWN | PWM_GEN_MODE_NO_SYNC);
    PWMGenPeriodSet(PWM_BASE_ADDR, PWM_GENERATOR, g_pwmPeriod);
    PWMPulseWidthSet(PWM_BASE_ADDR, PWM_OUTPUT_NUMBER, pulseWidth);
    PWMOutputInvert(PWM_BASE_ADDR, PWM_OUTPUT_BIT, false);
    PWMOutputState(PWM_BASE_ADDR, PWM_OUTPUT_BIT, true);
    PWMGenEnable(PWM_BASE_ADDR, PWM_GENERATOR);
}

int
main(void)
{
    bool lastSw1 = true;
    bool lastSw2 = true;

    ConfigureSystemClock();
    InitConsole();
    ConfigureButtons();
    ConfigurePWM();

    UARTprintf("\r\nExperiment 4: PWM generation and analysis\r\n");
    UARTprintf("PF2/M1PWM6 outputs 100 Hz PWM, duty cycle = 25%%.\r\n");
    UARTprintf("SW1/PF4: invert PWM output. SW2/PF0: enable/disable PWM output.\r\n");
    UARTprintf("Initial state: output enabled, normal polarity.\r\n");

    while(1)
    {
        bool sw1 = (GPIOPinRead(GPIO_PORTF_BASE, SW1_PIN) != 0);
        bool sw2 = (GPIOPinRead(GPIO_PORTF_BASE, SW2_PIN) != 0);

        if(lastSw1 && !sw1)
        {
            g_outputInverted = !g_outputInverted;
            PWMOutputInvert(PWM_BASE_ADDR, PWM_OUTPUT_BIT, g_outputInverted);
            UARTprintf("SW1 pressed: PWM polarity = %s\r\n",
                       g_outputInverted ? "inverted" : "normal");
            DelayMs(20);
        }

        if(lastSw2 && !sw2)
        {
            SetPWMOutputEnabled(!g_outputEnabled);
            UARTprintf("SW2 pressed: PWM output = %s\r\n",
                       g_outputEnabled ? "enabled" : "disabled");
            DelayMs(20);
        }

        lastSw1 = sw1;
        lastSw2 = sw2;
        DelayMs(10);
    }
}
