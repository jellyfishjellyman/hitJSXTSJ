#include <stdint.h>
#include "inc/tm4c123gh6pm.h"

int main(void)
{
    volatile uint32_t ui32Loop;

    // Enable Port F for the on-board RGB LED.
    SYSCTL_RCGC2_R = SYSCTL_RCGC2_GPIOF;

    // Insert a few cycles after enabling the peripheral.
    ui32Loop = SYSCTL_RCGC2_R;

    // PF1 = red LED, PF2 = blue LED.
    GPIO_PORTF_DIR_R = 0x06;
    GPIO_PORTF_DEN_R = 0x06;

    while(1)
    {
        // Experiment 1, part 1: alternate the red and blue LEDs.
        GPIO_PORTF_DATA_R = 0x02;

        for(ui32Loop = 0; ui32Loop < 200000; ui32Loop++)
        {
        }

        GPIO_PORTF_DATA_R = 0x04;

        for(ui32Loop = 0; ui32Loop < 200000; ui32Loop++)
        {
        }
    }
}
