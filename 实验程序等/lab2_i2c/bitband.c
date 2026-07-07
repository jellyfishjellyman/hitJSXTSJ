#include <stdbool.h>
#include <stdint.h>
#include "inc/hw_i2c.h"
#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "driverlib/gpio.h"
#include "driverlib/i2c.h"
#include "driverlib/pin_map.h"
#include "driverlib/sysctl.h"
#include "driverlib/uart.h"
#include "utils/uartstdio.h"

#define NUM_I2C_DATA 3
#define SLAVE_ADDRESS 0x3C

static void InitConsole(void)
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

int main(void)
{
    uint32_t txData[NUM_I2C_DATA] = { 'I', '2', 'C' };
    uint32_t rxData[NUM_I2C_DATA] = { 0, 0, 0 };
    uint32_t index;
    bool pass = true;

    SysCtlClockSet(SYSCTL_SYSDIV_1 | SYSCTL_USE_OSC | SYSCTL_OSC_MAIN |
                   SYSCTL_XTAL_16MHZ);

    SysCtlPeripheralEnable(SYSCTL_PERIPH_I2C0);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOB);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_I2C0) ||
          !SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOB))
    {
    }

    GPIOPinConfigure(GPIO_PB2_I2C0SCL);//时钟线
    GPIOPinConfigure(GPIO_PB3_I2C0SDA);//数据线
    GPIOPinTypeI2CSCL(GPIO_PORTB_BASE, GPIO_PIN_2);
    GPIOPinTypeI2C(GPIO_PORTB_BASE, GPIO_PIN_3);

    // Internal loopback lets the single LaunchPad act as both master and slave.
    HWREG(I2C0_BASE + I2C_O_MCR) |= 0x01;//内部回环模式

    I2CMasterInitExpClk(I2C0_BASE, SysCtlClockGet(), false);
    I2CSlaveEnable(I2C0_BASE);
    I2CSlaveInit(I2C0_BASE, SLAVE_ADDRESS);
    I2CMasterSlaveAddrSet(I2C0_BASE, SLAVE_ADDRESS, false);

    InitConsole();

    UARTprintf("Experiment 2: I2C master/slave loopback\r\n");
    UARTprintf("I2C0 on PB2(SCL) / PB3(SDA), 100kbps, slave addr 0x%02x\r\n\r\n",
               SLAVE_ADDRESS);

    UARTprintf("Master -> Slave\r\n");
    for(index = 0; index < NUM_I2C_DATA; index++)
    {
        UARTprintf("  TX[%d] = '%c' ... ", index, txData[index]);

        I2CMasterDataPut(I2C0_BASE, txData[index]);//把数据放进 Master 数据寄存器
        I2CMasterControl(I2C0_BASE, I2C_MASTER_CMD_SINGLE_SEND);

        while(!(I2CSlaveStatus(I2C0_BASE) & I2C_SLAVE_ACT_RREQ))
        {
        }

        rxData[index] = I2CSlaveDataGet(I2C0_BASE);//从 Slave 数据寄存器读取数据

        while(I2CMasterBusy(I2C0_BASE))
        {
        }

        UARTprintf("RX = '%c'\r\n", rxData[index]);
        if(rxData[index] != txData[index])
        {
            pass = false;
        }
    }

    for(index = 0; index < NUM_I2C_DATA; index++)
    {
        rxData[index] = 0;//初始化缓冲区
    }

    UARTprintf("\r\nSlave -> Master\r\n");
    I2CMasterSlaveAddrSet(I2C0_BASE, SLAVE_ADDRESS, true);//读模式

    I2CMasterControl(I2C0_BASE, I2C_MASTER_CMD_SINGLE_RECEIVE);
    while(!(I2CSlaveStatus(I2C0_BASE) & I2C_SLAVE_ACT_TREQ))
    {
    }

    for(index = 0; index < NUM_I2C_DATA; index++)
    {
        UARTprintf("  TX[%d] = '%c' ... ", index, txData[index]);

        I2CSlaveDataPut(I2C0_BASE, txData[index]);//Slave 把数据放进发送寄存器
        I2CMasterControl(I2C0_BASE, I2C_MASTER_CMD_SINGLE_RECEIVE);

        while(!(I2CSlaveStatus(I2C0_BASE) & I2C_SLAVE_ACT_TREQ))
        {
        }

        rxData[index] = I2CMasterDataGet(I2C0_BASE);
        UARTprintf("RX = '%c'\r\n", rxData[index]);

        if(rxData[index] != txData[index])
        {
            pass = false;
        }
    }

    UARTprintf("\r\nResult: %s\r\n", pass ? "PASS" : "FAIL");

    while(1)
    {
    }
}
