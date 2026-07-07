//*****************************************************************************
//
// led_task.c - LED task for Experiment 3.
//
//*****************************************************************************

#include <stdbool.h>
#include <stdint.h>

#include "inc/hw_memmap.h"
#include "driverlib/gpio.h"
#include "FreeRTOS.h"
#include "task.h"
#include "led_task.h"
#include "priorities.h"

#define LEDTASKSTACKSIZE        128
#define MS_TO_TICKS(ms)         ((portTickType)((((uint64_t)(ms)) * \
                                  configTICK_RATE_HZ + 999) / 1000))

extern volatile uint32_t g_ui32BlinkDelayMs;

//*****************************************************************************
//
// LEDTask controls the on-board blue LED on PF2.
//
//*****************************************************************************
static void
LEDTask(void *pvParameters)
{
    (void)pvParameters;

    while(1)
    {
        GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_2, GPIO_PIN_2);
        vTaskDelay(MS_TO_TICKS(g_ui32BlinkDelayMs));

        GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_2, 0);
        vTaskDelay(MS_TO_TICKS(g_ui32BlinkDelayMs));
    }
}

//*****************************************************************************
//
// Initializes the LED task.
//
//*****************************************************************************
uint32_t
LEDTaskInit(void)
{
    if(xTaskCreate(LEDTask, (signed portCHAR *)"LEDTask", LEDTASKSTACKSIZE,
                   NULL, tskIDLE_PRIORITY + PRIORITY_LED_TASK, NULL) != pdTRUE)
    {
        return(1);
    }

    return(0);
}
