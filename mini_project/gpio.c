#include "gpio.h"
#include "clock.h"
#include "tm4c123gh6pm.h"

/* port B[0:6] <- x7 pb
   port D[0:3] -> x4 LED
   port F[1:3] -> on_board LED */
void initGPIO(void)
{
    // ENABLE CLOCK
    SYSCTL_RCGCGPIO_R |= SYSCTL_RCGCGPIO_R5 | SYSCTL_RCGCGPIO_R3 | SYSCTL_RCGCGPIO_R1;
    _delay_cycles(3);

    GPIO_PORTB_DEN_R |= PB_MASK;
    GPIO_PORTB_DIR_R &= ~PB_MASK;
    GPIO_PORTB_PUR_R |= PB_MASK;
    GPIO_PORTB_IS_R  &= ~0x7F;  // Edge sensitive (not level)
    GPIO_PORTB_IBE_R &= ~0x7F;  // Controlled by IEV (single edge, not both)
    GPIO_PORTB_IEV_R &= ~0x7F;  // Falling edge (active-low press)
    GPIO_PORTB_ICR_R  =  0x7F;  // Clear any stale edge flags

    GPIO_PORTD_DEN_R |= PD_MASK;
    GPIO_PORTD_DIR_R |= PD_MASK;
    GPIO_PORTD_DR2R_R |= PD_MASK;
    GPIO_PORTD_DATA_R &= ~PD_MASK;

    GPIO_PORTF_DEN_R |= (PF1_MASK | PF2_MASK | PF3_MASK);
    GPIO_PORTF_DIR_R |= (PF1_MASK | PF2_MASK | PF3_MASK);
    GPIO_PORTF_DR2R_R |= (PF1_MASK | PF2_MASK | PF3_MASK);

    GREEN_LED_BBADDR = 0;
    BLUE_LED_BBADDR = 0;
    RED_LED_BBADDR = 0;
}

uint8_t getPressedButton(void)
{       // read interrupt of [6:0]
    uint8_t pressed = GPIO_PORTB_RIS_R & 0x7F;

    if (pressed) {
        // 1. Chord window (~75ms at 40MHz): gives the second finger time to land
        _delay_cycles(3000000);

        // 2. Sample whichever buttons are physically held down
        uint8_t valid_press = (~GPIO_PORTB_DATA_R) & 0x7F;

        // 3. Wait until ALL buttons are released (prevents trailing re-triggers)
        while ((~GPIO_PORTB_DATA_R & 0x7F) != 0);

        // 4. Release debounce window (~10ms)
        _delay_cycles(400000);

        // 5. Clear edge interrupt flags accumulated during press & release
        GPIO_PORTB_ICR_R = 0x7F;

        return valid_press;
    }

    return 0;
}
