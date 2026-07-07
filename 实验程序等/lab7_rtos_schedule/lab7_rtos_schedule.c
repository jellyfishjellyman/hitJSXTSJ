//*****************************************************************************
//
// freertos_demo.c - Simple FreeRTOS example.
//
// Copyright (c) 2012-2014 Texas Instruments Incorporated.  All rights reserved.
// Software License Agreement
//
// Texas Instruments (TI) is supplying this software for use solely and
// exclusively on TI's microcontroller products. The software is owned by
// TI and/or its suppliers, and is protected under applicable copyright
// laws. You may not combine this software with "viral" open-source
// software in order to form a larger program.
//
// THIS SOFTWARE IS PROVIDED "AS IS" AND WITH ALL FAULTS.
// NO WARRANTIES, WHETHER EXPRESS, IMPLIED OR STATUTORY, INCLUDING, BUT
// NOT LIMITED TO, IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE APPLY TO THIS SOFTWARE. TI SHALL NOT, UNDER ANY
// CIRCUMSTANCES, BE LIABLE FOR SPECIAL, INCIDENTAL, OR CONSEQUENTIAL
// DAMAGES, FOR ANY REASON WHATSOEVER.
//
// This is part of revision 2.1.0.12573 of the EK-TM4C123GXL Firmware Package.
//
// Experiment 7 completion: priority inversion analysis.
//
//*****************************************************************************

#include <stdbool.h>
#include <stdint.h>
#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "driverlib/gpio.h"
#include "driverlib/pin_map.h"
#include "driverlib/rom.h"
#include "driverlib/sysctl.h"
#include "driverlib/uart.h"
#include "utils/uartstdio.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#define MS_TO_TICKS(ms)         ((portTickType)((((uint64_t)(ms)) * \
                                  configTICK_RATE_HZ + 999) / 1000))

#define HIGH_PRIORITY           3
#define MEDIUM_PRIORITY         2
#define LOW_PRIORITY            1

#define HIGH_START_DELAY_MS     350
#define MEDIUM_START_DELAY_MS   120
#define HIGH_REPEAT_DELAY_MS    1800
#define MEDIUM_REPEAT_DELAY_MS  180
#define LOW_REPEAT_DELAY_MS     900
#define HIGH_EXEC_MS            180
#define MEDIUM_EXEC_MS          70
#define LOW_STEP_EXEC_MS        300
#define LOW_WORK_STEPS          5

#define LED_HIGH                GPIO_PIN_1
#define LED_MEDIUM              GPIO_PIN_2
#define LED_LOW                 GPIO_PIN_3
#define LED_ALL                 (LED_HIGH | LED_MEDIUM | LED_LOW)

//*****************************************************************************
//
// The mutex that protects concurrent access of UART from multiple tasks.
//
//*****************************************************************************
xSemaphoreHandle g_pUARTSemaphore;
xSemaphoreHandle xMutex = NULL;

//*****************************************************************************
//
// The error routine that is called if the driver library encounters an error.
//
//*****************************************************************************
#ifdef DEBUG
void
__error__(char *pcFilename, uint32_t ui32Line)
{
    (void)pcFilename;
    (void)ui32Line;
}
#endif

//*****************************************************************************
//
// This hook is called by FreeRTOS when an stack overflow error is detected.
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
// Configure the UART and its pins.  This must be called before UARTprintf().
//
//*****************************************************************************
void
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

static void
ConfigureLED(void)
{
    ROM_SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF))
    {
    }

    GPIOPinTypeGPIOOutput(GPIO_PORTF_BASE, LED_ALL);
    GPIOPinWrite(GPIO_PORTF_BASE, LED_ALL, 0);
}

static void
SafeUARTprintf(const char *pcFormat, uint32_t ui32Arg0, uint32_t ui32Arg1,
               uint32_t ui32Arg2, uint32_t ui32Arg3)
{
    if(g_pUARTSemaphore != NULL)
    {
        xSemaphoreTake(g_pUARTSemaphore, portMAX_DELAY);
    }

    UARTprintf(pcFormat, ui32Arg0, ui32Arg1, ui32Arg2, ui32Arg3);

    if(g_pUARTSemaphore != NULL)
    {
        xSemaphoreGive(g_pUARTSemaphore);
    }
}

static void
BusyExecute(uint32_t ui32ExecuteMs, uint8_t ui8LedPin)
{
    volatile uint32_t ui32Loop;
    portTickType xEndTime = xTaskGetTickCount() + MS_TO_TICKS(ui32ExecuteMs);

    GPIOPinWrite(GPIO_PORTF_BASE, ui8LedPin, ui8LedPin);
    while((int32_t)(xEndTime - xTaskGetTickCount()) > 0)
    {
        for(ui32Loop = 0; ui32Loop < 1200; ui32Loop++)
        {
        }
    }
    GPIOPinWrite(GPIO_PORTF_BASE, ui8LedPin, 0);
}

//*****************************************************************************
//
// High priority task.  It is delayed at startup so LowPriorityTask obtains the
// shared resource first, then it blocks on xMutex.
//
//*****************************************************************************
void
HighPriorityTask(void *pvParameters)
{
    (void)pvParameters;
    vTaskDelay(MS_TO_TICKS(HIGH_START_DELAY_MS));

    while(1)
    {
        SafeUARTprintf("[HIGH] is trying to get the mutex.\r\n", 0, 0, 0, 0);

        xSemaphoreTake(xMutex, portMAX_DELAY);
        SafeUARTprintf("[HIGH] Acquired mutex!\r\n", 0, 0, 0, 0);

        BusyExecute(HIGH_EXEC_MS, LED_HIGH);
        xSemaphoreGive(xMutex);

        SafeUARTprintf("[HIGH] released the mutex.\r\n", 0, 0, 0, 0);
        vTaskDelay(MS_TO_TICKS(HIGH_REPEAT_DELAY_MS));
    }
}

//*****************************************************************************
//
// Medium priority task.  It does not use xMutex, so it can preempt
// LowPriorityTask while HighPriorityTask is blocked.
//
//*****************************************************************************
void
MediumPriorityTask(void *pvParameters)
{
    (void)pvParameters;
    vTaskDelay(MS_TO_TICKS(MEDIUM_START_DELAY_MS));

    while(1)
    {
        SafeUARTprintf("[MID] Running without blocking\r\n", 0, 0, 0, 0);
        BusyExecute(MEDIUM_EXEC_MS, LED_MEDIUM);
        vTaskDelay(MS_TO_TICKS(MEDIUM_REPEAT_DELAY_MS));
    }
}

//*****************************************************************************
//
// Low priority task.  It takes xMutex first and holds the shared resource long
// enough to show priority inversion.
//
//*****************************************************************************
void
LowPriorityTask(void *pvParameters)
{
    uint32_t ui32Step;

    (void)pvParameters;

    while(1)
    {
        SafeUARTprintf("[LOW] is trying to get the mutex.\r\n", 0, 0, 0, 0);

        xSemaphoreTake(xMutex, portMAX_DELAY);
        SafeUARTprintf("[LOW] Acquired mutex!\r\n", 0, 0, 0, 0);

        for(ui32Step = 1; ui32Step <= LOW_WORK_STEPS; ui32Step++)
        {
            SafeUARTprintf("[LOW] Working (%u/5)...\r\n",
                           ui32Step, 0, 0, 0);
            BusyExecute(LOW_STEP_EXEC_MS, LED_LOW);
        }

        xSemaphoreGive(xMutex);

        SafeUARTprintf("[LOW] Released mutex!\r\n", 0, 0, 0, 0);
        vTaskDelay(MS_TO_TICKS(LOW_REPEAT_DELAY_MS));
    }
}

//*****************************************************************************
//
// Initialize FreeRTOS and start the initial set of tasks.
//
//*****************************************************************************
int
main(void)
{
    ROM_SysCtlClockSet(SYSCTL_SYSDIV_4 | SYSCTL_USE_PLL | SYSCTL_XTAL_16MHZ |
                       SYSCTL_OSC_MAIN);

    ConfigureUART();
    ConfigureLED();

    UARTprintf("\r\n\r\nWelcome to the EK-TM4C123GXL FreeRTOS PIP Demo!\r\n");

    g_pUARTSemaphore = xSemaphoreCreateMutex();

    vSemaphoreCreateBinary(xMutex);
    if((g_pUARTSemaphore == NULL) || (xMutex == NULL))
    {
        UARTprintf("Semaphore create failed\r\n");
        while(1)
        {
        }
    }

    UARTprintf("Creating HighPriorityTask\r\n");
    xTaskCreate(HighPriorityTask, (signed portCHAR *)"High",
                configMINIMAL_STACK_SIZE, NULL,
                tskIDLE_PRIORITY + HIGH_PRIORITY, NULL);

    UARTprintf("Creating MediumPriorityTask\r\n");
    xTaskCreate(MediumPriorityTask, (signed portCHAR *)"Medium",
                configMINIMAL_STACK_SIZE, NULL,
                tskIDLE_PRIORITY + MEDIUM_PRIORITY, NULL);

    UARTprintf("Creating LowPriorityTask\r\n");
    xTaskCreate(LowPriorityTask, (signed portCHAR *)"Low",
                configMINIMAL_STACK_SIZE, NULL,
                tskIDLE_PRIORITY + LOW_PRIORITY, NULL);

    UARTprintf("Start the scheduler\r\n");
    vTaskStartScheduler();

    while(1)
    {
    }
}
