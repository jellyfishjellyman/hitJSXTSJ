//*****************************************************************************
//
// lab8_priority_inheritance.c - Experiment 8 based on freertos_priority_handout.
//
// The teacher handout provides HighPriorityTask, MediumPriorityTask,
// LowPriorityTask, xMutex, UART setup and task creation.  This file completes
// those placeholders according to the lab guide's priority-inheritance flow.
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
#include "priorities.h"

#define TASK_STACK_SIZE             256
#define TASK_COUNT                  3
#define MUTEX_WORK_STEPS            5
#define MUTEX_WORK_STEP_MS          40
#define TASK_DELAY_UNIT_MS          150
#define MS_TO_TICKS(ms)             ((portTickType)((((uint64_t)(ms)) * \
                                      configTICK_RATE_HZ + 999) / 1000))

#define LED_LOW_TASK                GPIO_PIN_3
#define LED_MEDIUM_TASK             GPIO_PIN_2
#define LED_HIGH_TASK               GPIO_PIN_1
#define LED_ALL                     (LED_LOW_TASK | LED_MEDIUM_TASK | \
                                      LED_HIGH_TASK)

typedef struct
{
    uint32_t ui32Id;
    const char *pcName;
    uint32_t ui32BasePriority;
    uint8_t ui8LedPin;
    xTaskHandle xHandle;
} tExperimentTask;

//*****************************************************************************
//
// The mutex that protects concurrent access of UART from multiple tasks.
// This name is kept from the teacher handout.
//
//*****************************************************************************
xSemaphoreHandle g_pUARTSemaphore;//保留

//*****************************************************************************
//
// Shared mutex resource used by Experiment 8.  All three tasks compete for it.
//
//*****************************************************************************
xSemaphoreHandle xMutex = NULL;

static tExperimentTask g_sLowTask =
{
    0, "LOW", PRIORITY_TASK0_LOW, LED_LOW_TASK, NULL
};

static tExperimentTask g_sMediumTask =
{
    1, "MID", PRIORITY_TASK1_MID, LED_MEDIUM_TASK, NULL
};

static tExperimentTask g_sHighTask =
{
    2, "HIGH", PRIORITY_TASK2_HIGH, LED_HIGH_TASK, NULL
};

static tExperimentTask *g_ppsTasks[TASK_COUNT] =
{
    &g_sLowTask,
    &g_sMediumTask,
    &g_sHighTask
};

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
// This hook is called by FreeRTOS when a stack overflow error is detected.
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
ConfigureLEDs(void)
{
    ROM_SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF))
    {
    }

    GPIOPinTypeGPIOOutput(GPIO_PORTF_BASE, LED_ALL);
    GPIOPinWrite(GPIO_PORTF_BASE, LED_ALL, 0);
}

static tExperimentTask *
TaskFromHandle(xTaskHandle xTask)
{
    uint32_t ui32Index;

    for(ui32Index = 0; ui32Index < TASK_COUNT; ui32Index++)
    {
        if(g_ppsTasks[ui32Index]->xHandle == xTask)
        {
            return g_ppsTasks[ui32Index];
        }
    }

    return NULL;
}

static void
ApplyPIPIfNeeded(tExperimentTask *psWaitingTask)//优先级继承
{
    xTaskHandle xOwner;
    tExperimentTask *psOwnerTask;
    unsigned portBASE_TYPE uxOwnerPriority;

    xOwner = xSemaphoreGetMutexHolder(xMutex);
    psOwnerTask = TaskFromHandle(xOwner);

    if(psOwnerTask == NULL)
    {
        return;
    }

    uxOwnerPriority = uxTaskPriorityGet(xOwner);

    if(uxOwnerPriority < psWaitingTask->ui32BasePriority)
    {
        if(uxOwnerPriority < PRIORITY_INHERITANCE_PIP)
        {
            vTaskPrioritySet(xOwner, PRIORITY_INHERITANCE_PIP);
        }

        UARTprintf("[PIP] %s waits; %s inherits priority %u.\r\n",
                   psWaitingTask->pcName, psOwnerTask->pcName,
                   PRIORITY_INHERITANCE_PIP);
    }
}

static void
TakeMutexWithPIP(tExperimentTask *psTask)
{
    UARTprintf("[%s] is trying to get the mutex.\r\n", psTask->pcName);

    if(xSemaphoreTake(xMutex, (portTickType)0) != pdTRUE)
    {
        ApplyPIPIfNeeded(psTask);//如果没拿到（说明锁被别人占着），手动触发优先级继承
        xSemaphoreTake(xMutex, portMAX_DELAY);
    }

    UARTprintf("[%s] Acquired mutex!\r\n", psTask->pcName);
}

static void
WorkWhileHoldingMutex(tExperimentTask *psTask)
{
    uint32_t ui32Step;
    unsigned portBASE_TYPE uxCurrentPriority;

    GPIOPinWrite(GPIO_PORTF_BASE, LED_ALL, psTask->ui8LedPin);

    for(ui32Step = 1; ui32Step <= MUTEX_WORK_STEPS; ui32Step++)
    {
        uxCurrentPriority = uxTaskPriorityGet(NULL);
        UARTprintf("[%s] Working (%u/%u), current priority=%u...\r\n",
                   psTask->pcName, ui32Step, MUTEX_WORK_STEPS,
                   uxCurrentPriority);
        vTaskDelay(MS_TO_TICKS(MUTEX_WORK_STEP_MS));
    }

    GPIOPinWrite(GPIO_PORTF_BASE, LED_ALL, 0);
}

static void
GiveMutexAndRestorePriority(tExperimentTask *psTask)
{
    unsigned portBASE_TYPE uxCurrentPriority;

    xSemaphoreGive(xMutex);
    UARTprintf("[%s] Released mutex!\r\n", psTask->pcName);

    uxCurrentPriority = uxTaskPriorityGet(NULL);
    if(uxCurrentPriority != psTask->ui32BasePriority)
    {
        vTaskPrioritySet(NULL, psTask->ui32BasePriority);
        UARTprintf("[%s] Priority restored: base priority=%u, current "
                   "priority=%u\r\n", psTask->pcName,
                   psTask->ui32BasePriority, uxTaskPriorityGet(NULL));
    }
}

static void
RunExperimentTask(tExperimentTask *psTask)
{
    uint32_t ui32DelayAfterReleaseMs;

    ui32DelayAfterReleaseMs = (TASK_COUNT - psTask->ui32Id) *
                              TASK_DELAY_UNIT_MS;

    while(1)
    {
        TakeMutexWithPIP(psTask);
        WorkWhileHoldingMutex(psTask);
        GiveMutexAndRestorePriority(psTask);

        vTaskDelay(MS_TO_TICKS(ui32DelayAfterReleaseMs));
    }
}

//*****************************************************************************
//
// High-priority task, corresponding to TASK2 in the lab guide.
//
//*****************************************************************************
void
HighPriorityTask(void *pvParameters)
{
    (void)pvParameters;
    RunExperimentTask(&g_sHighTask);
}

//*****************************************************************************
//
// Medium-priority task, corresponding to TASK1 in the lab guide.
//
//*****************************************************************************
void
MediumPriorityTask(void *pvParameters)
{
    (void)pvParameters;
    RunExperimentTask(&g_sMediumTask);
}

//*****************************************************************************
//
// Low-priority task, corresponding to TASK0 in the lab guide.
//
//*****************************************************************************
void
LowPriorityTask(void *pvParameters)
{
    (void)pvParameters;
    RunExperimentTask(&g_sLowTask);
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
    ConfigureLEDs();

    UARTprintf("\r\n\r\nWelcome to the EK-TM4C123GXL FreeRTOS PIP Demo!\r\n");

    g_pUARTSemaphore = xSemaphoreCreateMutex();//保留

    // Experiment 8 uses a mutex resource shared by all three tasks.
    xMutex = xSemaphoreCreateMutex();
    if(xMutex == NULL)
    {
        UARTprintf("ERROR: xMutex create failed\r\n");
        while(1)
        {
        }
    }

    UARTprintf("Creating HighPriorityTask\r\n");
    xTaskCreate(HighPriorityTask, (signed portCHAR *)"High",
                TASK_STACK_SIZE, NULL, PRIORITY_TASK2_HIGH,
                &g_sHighTask.xHandle);

    UARTprintf("Creating MediumPriorityTask\r\n");
    xTaskCreate(MediumPriorityTask, (signed portCHAR *)"Medium",
                TASK_STACK_SIZE, NULL, PRIORITY_TASK1_MID,
                &g_sMediumTask.xHandle);

    UARTprintf("Creating LowPriorityTask\r\n");
    xTaskCreate(LowPriorityTask, (signed portCHAR *)"Low",
                TASK_STACK_SIZE, NULL, PRIORITY_TASK0_LOW,
                &g_sLowTask.xHandle);

    UARTprintf("Start the scheduler\r\n");
    vTaskStartScheduler();

    while(1)
    {
    }
}
