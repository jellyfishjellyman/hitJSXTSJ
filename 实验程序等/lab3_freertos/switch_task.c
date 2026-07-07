//*****************************************************************************
//
// switch_task.c - SW1 task for Experiment 3.
//
//*****************************************************************************

#include <stdbool.h>
#include <stdint.h>

#include "inc/hw_memmap.h"
#include "driverlib/gpio.h"
#include "utils/uartstdio.h"
#include "FreeRTOS.h"
#include "task.h"
#include "switch_task.h"
#include "priorities.h"

#define SWITCHTASKSTACKSIZE     128
#define SWITCH_POLL_MS          20
#define SWITCH_DEBOUNCE_MS      80
#define DELAY_STEP_MS           500
#define DELAY_MIN_MS            500
#define DELAY_MAX_MS            2000
#define MS_TO_TICKS(ms)         ((portTickType)((((uint64_t)(ms)) * \
                                  configTICK_RATE_HZ + 999) / 1000))

extern volatile uint32_t g_ui32BlinkDelayMs;

//*****************************************************************************
//
// SwitchTask polls SW1 on PF4 and changes the LED blink delay.
//
//*****************************************************************************
static void
SwitchTask(void *pvParameters)
{
    bool bWasPressed = false;

    (void)pvParameters;

    while(1)
    {
        bool bPressed = (GPIOPinRead(GPIO_PORTF_BASE, GPIO_PIN_4) == 0);

        if(bPressed && !bWasPressed)
        {
            uint32_t ui32NextDelay = g_ui32BlinkDelayMs + DELAY_STEP_MS;

            if(ui32NextDelay > DELAY_MAX_MS)
            {
                ui32NextDelay = DELAY_MIN_MS;
            }

            g_ui32BlinkDelayMs = ui32NextDelay;
            UARTprintf("SW1 pressed, LED delay = %d ms\n", g_ui32BlinkDelayMs);

            vTaskDelay(MS_TO_TICKS(SWITCH_DEBOUNCE_MS));
        }

        bWasPressed = bPressed;
        vTaskDelay(MS_TO_TICKS(SWITCH_POLL_MS));
    }
}

//*****************************************************************************
//
// Initializes the switch task.
//
//*****************************************************************************
uint32_t
SwitchTaskInit(void)
{
    if(xTaskCreate(SwitchTask, (signed portCHAR *)"SwitchTask",
                   SWITCHTASKSTACKSIZE, NULL, tskIDLE_PRIORITY +
                   PRIORITY_SWITCH_TASK, NULL) != pdTRUE)
    {
        return(1);
    }

    return(0);
}
