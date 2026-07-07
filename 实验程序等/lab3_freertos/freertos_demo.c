//*****************************************************************************
//
// freertos_demo.c - Experiment 3: FreeRTOS port verification.
//
//*****************************************************************************

#include <stdbool.h>
#include <stdint.h>

#include "inc/hw_memmap.h"
#include "driverlib/gpio.h"
#include "driverlib/pin_map.h"
#include "driverlib/rom.h"
#include "driverlib/sysctl.h"
#include "driverlib/uart.h"
#include "utils/uartstdio.h"

#include "FreeRTOS.h"
#include "task.h"
#include "led_task.h"
#include "switch_task.h"

//*****************************************************************************
//
// The LED blink delay shared by LEDTask and SwitchTask.  SwitchTask changes
// this value when SW1 is pressed; LEDTask reads it before each delay.
//
//*****************************************************************************
volatile uint32_t g_ui32BlinkDelayMs = 500;

//*****************************************************************************
//
// This hook is called by FreeRTOS when a stack overflow is detected.
//
//*****************************************************************************
void
vApplicationStackOverflowHook(xTaskHandle *pxTask, char *pcTaskName)
{
    (void)pxTask;
    (void)pcTaskName;

    while(1)
    {
    }
}

//*****************************************************************************
//
// Configure UART0 for 115200 baud debug output.
//
//*****************************************************************************
static void
ConfigureUART(void)
{
    ROM_SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOA);
    ROM_SysCtlPeripheralEnable(SYSCTL_PERIPH_UART0);

    ROM_GPIOPinConfigure(GPIO_PA0_U0RX);
    ROM_GPIOPinConfigure(GPIO_PA1_U0TX);
    ROM_GPIOPinTypeUART(GPIO_PORTA_BASE, GPIO_PIN_0 | GPIO_PIN_1);

    UARTClockSourceSet(UART0_BASE, UART_CLOCK_PIOSC);
    UARTStdioConfig(0, 115200, 16000000);
}

//*****************************************************************************
//
// Configure system clock and Port F pins used by the experiment.
//
//*****************************************************************************
static void
ConfigureBoard(void)
{
    ROM_SysCtlClockSet(SYSCTL_SYSDIV_5 | SYSCTL_USE_PLL | SYSCTL_XTAL_16MHZ |
                       SYSCTL_OSC_MAIN);

    ROM_SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF))
    {
    }

    GPIOPinTypeGPIOOutput(GPIO_PORTF_BASE, GPIO_PIN_2);
    GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_2, 0);

    GPIOPinTypeGPIOInput(GPIO_PORTF_BASE, GPIO_PIN_4);
    GPIOPadConfigSet(GPIO_PORTF_BASE, GPIO_PIN_4, GPIO_STRENGTH_2MA,
                     GPIO_PIN_TYPE_STD_WPU);
}

//*****************************************************************************
//
// Initialize FreeRTOS tasks and start the scheduler.
//
//*****************************************************************************
int
main(void)
{
    ConfigureBoard();
    ConfigureUART();

    UARTprintf("\n\nExperiment 3: FreeRTOS port on EK-TM4C123GXL\n");
    UARTprintf("PF2 blue LED blinks. Press SW1/PF4 to change delay.\n");
    UARTprintf("Current LED delay = %d ms\n", g_ui32BlinkDelayMs);

    if(LEDTaskInit() != 0)
    {
        while(1)
        {
        }
    }

    if(SwitchTaskInit() != 0)
    {
        while(1)
        {
        }
    }

    vTaskStartScheduler();

    while(1)
    {
    }
}
