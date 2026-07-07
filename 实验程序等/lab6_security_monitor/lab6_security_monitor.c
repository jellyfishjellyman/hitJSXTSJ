#include <stdbool.h>
#include <stdint.h>
#include "inc/hw_gpio.h"
#include "inc/hw_ints.h"
#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "driverlib/gpio.h"
#include "driverlib/interrupt.h"
#include "driverlib/pin_map.h"
#include "driverlib/pwm.h"
#include "driverlib/sysctl.h"
#include "driverlib/uart.h"
#include "utils/uartstdio.h"

#define SYSTEM_CLOCK_HZ         40000000
#define PWM_CLOCK_DIV           SYSCTL_PWMDIV_8
#define PWM_CLOCK_HZ            (SYSTEM_CLOCK_HZ / 8)

#define SERVO_PWM_BASE          PWM0_BASE
#define SERVO_PWM_PERIPH        SYSCTL_PERIPH_PWM0
#define SERVO_PWM_GEN           PWM_GEN_0
#define SERVO_PWM_OUT           PWM_OUT_0
#define SERVO_PWM_OUT_BIT       PWM_OUT_0_BIT
#define SERVO_GPIO_PERIPH       SYSCTL_PERIPH_GPIOB
#define SERVO_GPIO_BASE         GPIO_PORTB_BASE
#define SERVO_GPIO_PIN          GPIO_PIN_6
#define SERVO_PWM_PERIOD        (PWM_CLOCK_HZ / 50)
#define SERVO_MIN_PULSE_US      1000
#define SERVO_CENTER_PULSE_US   1500
#define SERVO_MAX_PULSE_US      2000
#define SERVO_ALERT_ANGLE       90

#define RGB_PWM_BASE            PWM1_BASE
#define RGB_PWM_PERIPH          SYSCTL_PERIPH_PWM1
#define RGB_GEN_RED             PWM_GEN_2
#define RGB_GEN_BLUE_GREEN      PWM_GEN_3
#define RGB_RED_OUT             PWM_OUT_5
#define RGB_BLUE_OUT            PWM_OUT_6
#define RGB_GREEN_OUT           PWM_OUT_7
#define RGB_OUT_BITS            (PWM_OUT_5_BIT | PWM_OUT_6_BIT | PWM_OUT_7_BIT)
#define RGB_GPIO_PERIPH         SYSCTL_PERIPH_GPIOF
#define RGB_GPIO_BASE           GPIO_PORTF_BASE
#define RGB_GPIO_PINS           (GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3)
#define RGB_PWM_PERIOD          25000
#define RGB_BREATH_STEP         250
#define RGB_REPORT_INTERVAL     40

#define IR_GPIO_PERIPH          SYSCTL_PERIPH_GPIOF
#define IR_GPIO_BASE            GPIO_PORTF_BASE
#define IR_GPIO_PIN             GPIO_PIN_0
#define IR_INT                  INT_GPIOF
#define IR_ACTIVE_LOW           false

#define SERVO_SCAN_STEP_DEG     2
#define MAIN_LOOP_DELAY_MS      20
#define ALERT_HOLD_TICKS        150

typedef enum
{
    MODE_STOPPED = 0,
    MODE_RUNNING
} tSystemMode;

static volatile bool g_irEvent = false;
static uint32_t g_intrusionCount = 0;
static tSystemMode g_systemMode = MODE_STOPPED;
static int32_t g_servoAngle = 0;
static int32_t g_servoDirection = SERVO_SCAN_STEP_DEG;
static uint32_t g_alertTicks = 0;
static uint32_t g_rgbLevel = 1;
static int32_t g_rgbDelta = RGB_BREATH_STEP;
static bool g_irLatched = false;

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
    SysCtlPWMClockSet(PWM_CLOCK_DIV);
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
ConfigureServoPWM(void)
{
    SysCtlPeripheralEnable(SERVO_PWM_PERIPH);
    SysCtlPeripheralEnable(SERVO_GPIO_PERIPH);
    while(!SysCtlPeripheralReady(SERVO_PWM_PERIPH) ||
          !SysCtlPeripheralReady(SERVO_GPIO_PERIPH))
    {
    }

    GPIOPinConfigure(GPIO_PB6_M0PWM0);
    GPIOPinTypePWM(SERVO_GPIO_BASE, SERVO_GPIO_PIN);

    PWMGenConfigure(SERVO_PWM_BASE, SERVO_PWM_GEN,
                    PWM_GEN_MODE_DOWN | PWM_GEN_MODE_NO_SYNC);
    PWMGenPeriodSet(SERVO_PWM_BASE, SERVO_PWM_GEN, SERVO_PWM_PERIOD);
    PWMPulseWidthSet(SERVO_PWM_BASE, SERVO_PWM_OUT,
                     ((uint64_t)PWM_CLOCK_HZ * SERVO_CENTER_PULSE_US) / 1000000);
    PWMOutputState(SERVO_PWM_BASE, SERVO_PWM_OUT_BIT, true);
    PWMGenEnable(SERVO_PWM_BASE, SERVO_PWM_GEN);
}

static void
SetServoAngle(uint32_t angle)
{
    uint32_t pulseUs;
    uint32_t pulseTicks;

    if(angle > 180)
    {
        angle = 180;
    }

    if(angle <= 90)
    {
        pulseUs = SERVO_MIN_PULSE_US +
                  ((SERVO_CENTER_PULSE_US - SERVO_MIN_PULSE_US) * angle) / 90;
    }
    else
    {
        pulseUs = SERVO_CENTER_PULSE_US +
                  ((SERVO_MAX_PULSE_US - SERVO_CENTER_PULSE_US) *
                   (angle - 90)) / 90;
    }

    pulseTicks = ((uint64_t)PWM_CLOCK_HZ * pulseUs) / 1000000;
    if(pulseTicks >= SERVO_PWM_PERIOD)
    {
        pulseTicks = SERVO_PWM_PERIOD - 1;
    }

    PWMPulseWidthSet(SERVO_PWM_BASE, SERVO_PWM_OUT, pulseTicks);
}

static void
ConfigureRGBPWM(void)
{
    SysCtlPeripheralEnable(RGB_PWM_PERIPH);
    SysCtlPeripheralEnable(RGB_GPIO_PERIPH);
    while(!SysCtlPeripheralReady(RGB_PWM_PERIPH) ||
          !SysCtlPeripheralReady(RGB_GPIO_PERIPH))
    {
    }

    GPIOPinConfigure(GPIO_PF1_M1PWM5);
    GPIOPinConfigure(GPIO_PF2_M1PWM6);
    GPIOPinConfigure(GPIO_PF3_M1PWM7);
    GPIOPinTypePWM(RGB_GPIO_BASE, RGB_GPIO_PINS);

    PWMGenConfigure(RGB_PWM_BASE, RGB_GEN_RED,
                    PWM_GEN_MODE_DOWN | PWM_GEN_MODE_NO_SYNC);
    PWMGenConfigure(RGB_PWM_BASE, RGB_GEN_BLUE_GREEN,
                    PWM_GEN_MODE_DOWN | PWM_GEN_MODE_NO_SYNC);
    PWMGenPeriodSet(RGB_PWM_BASE, RGB_GEN_RED, RGB_PWM_PERIOD);
    PWMGenPeriodSet(RGB_PWM_BASE, RGB_GEN_BLUE_GREEN, RGB_PWM_PERIOD);
    PWMPulseWidthSet(RGB_PWM_BASE, RGB_RED_OUT, 1);
    PWMPulseWidthSet(RGB_PWM_BASE, RGB_BLUE_OUT, 1);
    PWMPulseWidthSet(RGB_PWM_BASE, RGB_GREEN_OUT, 1);
    PWMOutputState(RGB_PWM_BASE, RGB_OUT_BITS, true);
    PWMGenEnable(RGB_PWM_BASE, RGB_GEN_RED);
    PWMGenEnable(RGB_PWM_BASE, RGB_GEN_BLUE_GREEN);
}

static void
SetRGBAlarm(bool enabled)
{
    if(!enabled)
    {
        PWMPulseWidthSet(RGB_PWM_BASE, RGB_RED_OUT, 1);
        PWMPulseWidthSet(RGB_PWM_BASE, RGB_BLUE_OUT, 1);
        PWMPulseWidthSet(RGB_PWM_BASE, RGB_GREEN_OUT, 1);
        return;
    }

    PWMPulseWidthSet(RGB_PWM_BASE, RGB_RED_OUT, g_rgbLevel);
    PWMPulseWidthSet(RGB_PWM_BASE, RGB_BLUE_OUT, (g_rgbLevel * 2) / 3);
    PWMPulseWidthSet(RGB_PWM_BASE, RGB_GREEN_OUT, RGB_PWM_PERIOD / 20);

    if(g_rgbDelta > 0 && g_rgbLevel >= (RGB_PWM_PERIOD - RGB_BREATH_STEP))
    {
        g_rgbDelta = -RGB_BREATH_STEP;
    }
    else if(g_rgbDelta < 0 && g_rgbLevel <= RGB_BREATH_STEP)
    {
        g_rgbDelta = RGB_BREATH_STEP;
    }

    g_rgbLevel += g_rgbDelta;
}

static void
UnlockPF0(void)
{
    HWREG(GPIO_PORTF_BASE + GPIO_O_LOCK) = GPIO_LOCK_KEY;
    HWREG(GPIO_PORTF_BASE + GPIO_O_CR) |= IR_GPIO_PIN;
    HWREG(GPIO_PORTF_BASE + GPIO_O_LOCK) = 0;
}

static void
ConfigureIRInterrupt(void)
{
    SysCtlPeripheralEnable(IR_GPIO_PERIPH);
    while(!SysCtlPeripheralReady(IR_GPIO_PERIPH))
    {
    }

    UnlockPF0();
    GPIOPinTypeGPIOInput(IR_GPIO_BASE, IR_GPIO_PIN);
    GPIOPadConfigSet(IR_GPIO_BASE, IR_GPIO_PIN, GPIO_STRENGTH_2MA,
                     GPIO_PIN_TYPE_STD_WPU);
    GPIOIntDisable(IR_GPIO_BASE, IR_GPIO_PIN);
    GPIOIntClear(IR_GPIO_BASE, IR_GPIO_PIN);
    GPIOIntTypeSet(IR_GPIO_BASE, IR_GPIO_PIN, GPIO_BOTH_EDGES);
    GPIOIntEnable(IR_GPIO_BASE, IR_GPIO_PIN);
    IntEnable(IR_INT);
}

static bool
ReadIRActive(void)
{
    bool high = (GPIOPinRead(IR_GPIO_BASE, IR_GPIO_PIN) != 0);

    return IR_ACTIVE_LOW ? !high : high;
}

void
GPIOPortFIntHandler(void)
{
    uint32_t status = GPIOIntStatus(IR_GPIO_BASE, true);

    GPIOIntClear(IR_GPIO_BASE, status);
    if((status & IR_GPIO_PIN) != 0)
    {
        g_irEvent = true;
    }
}

static bool
ReadConsoleCommand(char *cmd)
{
    int32_t ch = UARTCharGetNonBlocking(UART0_BASE);

    if(ch == -1)
    {
        return false;
    }

    *cmd = (char)ch;
    return true;
}

static void
PrintHelp(void)
{
    UARTprintf("\r\nCommands: s=start, x=stop, q=status, h=help\r\n");
    UARTprintf("IR sensor: PF0 input, both-edge interrupt plus level check.\r\n");
    UARTprintf("Servo: PB6/M0PWM0, 50 Hz, scan 0-180 deg, alert at 90 deg.\r\n");
    UARTprintf("Alarm LED: PF1/PF2/PF3 RGB breathing PWM.\r\n");
}

static void
HandleCommand(char cmd)
{
    if(cmd == 's' || cmd == 'S')
    {
        g_systemMode = MODE_RUNNING;
        UARTprintf("\r\nSystem started.\r\n");
    }
    else if(cmd == 'x' || cmd == 'X')
    {
        g_systemMode = MODE_STOPPED;
        g_alertTicks = 0;
        g_irLatched = false;
        SetRGBAlarm(false);
        UARTprintf("\r\nSystem stopped.\r\n");
    }
    else if(cmd == 'q' || cmd == 'Q')
    {
        UARTprintf("\r\nMode=%s, angle=%d, alert=%u, events=%u, PF0=%u, IR=%s\r\n",
                   (g_systemMode == MODE_RUNNING) ? "RUN" : "STOP",
                   g_servoAngle, g_alertTicks, g_intrusionCount,
                   GPIOPinRead(IR_GPIO_BASE, IR_GPIO_PIN) ? 1 : 0,
                   ReadIRActive() ? "ACTIVE" : "idle");
    }
    else if(cmd == 'h' || cmd == 'H' || cmd == '?')
    {
        PrintHelp();
    }
}

static void
RunScanMode(void)
{
    SetServoAngle((uint32_t)g_servoAngle);

    g_servoAngle += g_servoDirection;
    if(g_servoAngle >= 180)
    {
        g_servoAngle = 180;
        g_servoDirection = -SERVO_SCAN_STEP_DEG;
    }
    else if(g_servoAngle <= 0)
    {
        g_servoAngle = 0;
        g_servoDirection = SERVO_SCAN_STEP_DEG;
    }

    SetRGBAlarm(false);
}

static void
RunAlertMode(void)
{
    SetServoAngle(SERVO_ALERT_ANGLE);
    g_servoAngle = SERVO_ALERT_ANGLE;
    SetRGBAlarm(true);

    if(g_alertTicks > 0)
    {
        g_alertTicks--;
    }
}

int
main(void)
{
    char cmd;
    uint32_t reportDivider = 0;
    bool irActive;

    ConfigureSystemClock();
    InitConsole();
    ConfigureServoPWM();
    ConfigureRGBPWM();
    ConfigureIRInterrupt();
    IntMasterEnable();

    UARTprintf("\r\nExperiment 6: security monitor control system\r\n");
    PrintHelp();
    UARTprintf("Type 's' to start.\r\n");

    while(1)
    {
        if(ReadConsoleCommand(&cmd))
        {
            HandleCommand(cmd);
        }

        irActive = ReadIRActive();
        if(g_irEvent)
        {
            g_irEvent = false;
            irActive = ReadIRActive();
        }

        if(g_systemMode == MODE_RUNNING && irActive)
        {
            if(!g_irLatched)
            {
                g_intrusionCount++;
                UARTprintf("\r\nALERT: intrusion detected, servo points to %u deg. Count=%u\r\n",
                           SERVO_ALERT_ANGLE, g_intrusionCount);
            }

            g_irLatched = true;
            g_alertTicks = ALERT_HOLD_TICKS;
        }
        else if(!irActive)
        {
            g_irLatched = false;
        }

        if(g_systemMode == MODE_RUNNING)
        {
            if(g_alertTicks > 0)
            {
                RunAlertMode();
            }
            else
            {
                RunScanMode();
            }
        }
        else
        {
            SetRGBAlarm(false);
        }

        if(reportDivider == 0)
        {
            UARTprintf("mode=%s angle=%3d alert=%3u PF0=%u IR=%s events=%u\r\n",
                       (g_systemMode == MODE_RUNNING) ? "RUN " : "STOP",
                       g_servoAngle, g_alertTicks,
                       GPIOPinRead(IR_GPIO_BASE, IR_GPIO_PIN) ? 1 : 0,
                       irActive ? "ACTIVE" : "idle  ",
                       g_intrusionCount);
        }

        reportDivider = (reportDivider + 1) % RGB_REPORT_INTERVAL;
        DelayMs(MAIN_LOOP_DELAY_MS);
    }
}
