// Tasks
// J Losh

// Student Name: WON(Brian) HEO, 11/2026

//-----------------------------------------------------------------------------
// Hardware Target
//-----------------------------------------------------------------------------
// Target uC:       TM4C123GH6PM
// System Clock:    40 MHz

//-----------------------------------------------------------------------------
// Device includes, defines, and assembler directives
//-----------------------------------------------------------------------------
#include <stdint.h>
#include <stdbool.h>
#include "tm4c123gh6pm.h"
#include "gpio.h"		// gpio driver
#include "wait.h"       // waitMs()
#include "kernel.h"     // wait(), yield()
#include "tasks.h"
#include "mm.h"         // malloc from lengthyfn()

// REQUIRED: Change ports as needed below for your LEDs
// internal resistor(R9) unsoldered for PD0<>PB6
#define BLUE_LED   PORTF,2 // on-board blue LED
#define RED_LED    PORTD,0 // off-board red LED (PD0)
#define ORANGE_LED PORTD,1 // off-board orange LED (PD1)
#define YELLOW_LED PORTD,3 // off-board yellow LED (PD3)
#define GREEN_LED  PORTD,2 // off-board green LED  (PD2)

#define PB_MASK     0X7F        // 0x0111.1111 PB0~PB6
#define PD_MASK     0X0F        // 0x1111      PD0~PD3
#define PF2_MASK    0X00000004  // BLUE_LED
//#define PF3_MASK  0X00000008  // GREEN_LED
//#define PF1_MASK  0X00000002  // RED_LED
static void initGPIOonboardLED(void);
static void initGPIOLED(void);
static void initGPIOPB(void);

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

// Initialize Hardware
// REQUIRED: Add initialization for LEDs
//           Add initialization for 7 pushbuttons
void initHw(void)
{
    // Setup LEDs and pushbuttons
    initGPIOPB();	        // PortB[0:6] <- x7 pb
    initGPIOLED();	        // PortD[0:3] -> x4 led
    initGPIOonboardLED();   // PortF[2] -> blue onboard led

    // Power-up flash
    setPinValue(GREEN_LED, 1);
    waitMicrosecond(250000);
    setPinValue(GREEN_LED, 0);
    waitMicrosecond(250000);
}

// REQUIRED: add code to return a value from 0-127 indicating which of 7 PBs are pressed
uint8_t readPbs(void)
{   
    return (~getPortValue(PORTB)) & PB_MASK;
}

// one task must be ready at all times or the scheduler will fail
// the idle task is implemented for this purpose
void idle(void)
{
    while(true)
    {
        setPinValue(ORANGE_LED, 1);
        waitMicrosecond(1000);
        setPinValue(ORANGE_LED, 0);
        yield();
    }
}

void flash4Hz(void)
{
    while(true)
    {
        setPinValue(GREEN_LED, !getPinValue(GREEN_LED));
        sleep(125);
    }
}

void oneshot(void)
{
    while(true)
    {
        wait(flashReq);
        setPinValue(YELLOW_LED, 1);
        sleep(1000);
        setPinValue(YELLOW_LED, 0);
    }
}

void partOfLengthyFn(void)
{
    // represent some lengthy operation
    waitMicrosecond(990);
    // give another process a chance to run
    yield();
}

void lengthyFn(void)
{
    uint16_t i;
    uint8_t *mem;
    mem = malloc_from_heap(5000 * sizeof(uint8_t));
    while(true)
    {
        lock(resource);
        for (i = 0; i < 5000; i++)
        {
            partOfLengthyFn();
            mem[i] = i % 256;
        }
        setPinValue(RED_LED, !getPinValue(RED_LED));
        unlock(resource);
    }
}

void readKeys(void)
{
    uint8_t buttons;
    while(true)
    {
        wait(keyReleased);
        buttons = 0;
        while (buttons == 0)
        {
            buttons = readPbs();
            yield();
        }
        post(keyPressed);
        if ((buttons & 1) != 0)
        {
            setPinValue(YELLOW_LED, !getPinValue(YELLOW_LED));
            setPinValue(RED_LED, 1);
        }
        if ((buttons & 2) != 0)
        {
            post(flashReq);
            setPinValue(RED_LED, 0);
        }
        if ((buttons & 4) != 0)
        {
            restartThread(flash4Hz);
        }
        if ((buttons & 8) != 0)
        {
            killThread(flash4Hz);
        }
        if ((buttons & 16) != 0)
        {
            setThreadPriority(lengthyFn, 4);
        }
        yield();
    }
}

void debounce(void)
{
    uint8_t count;
    while(true)
    {
        wait(keyPressed);
        count = 10;
        while (count != 0)
        {
            sleep(10);
            if (readPbs() == 0)
                count--;
            else
                count = 10;
        }
        post(keyReleased);
    }
}

void uncooperative(void)
{
    while(true)
    {
        while (readPbs() == 64)
        {
        }
        yield();
    }
}

void errant(void)
{
    uint32_t* p = (uint32_t*)0x20000000;
    while(true)
    {
        while (readPbs() == 32)
        {
            *p = 0;
        }
        yield();
    }
}

void important(void)
{
    while(true)
    {
        lock(resource);
        setPinValue(BLUE_LED, 1);
        sleep(1000);
        setPinValue(BLUE_LED, 0);
        unlock(resource);
    }
}

static void initGPIOPB(void)
{
    // 1. ENABLE CLOCK
    enablePort(PORTB);

    // 2. CONFIG DIR, DEN, AMSEL, PUR, INTERRUPT(IS, IBE, IEV)
    uint8_t pin;

    for (pin = 0; pin < 7; pin++) {
        selectPinDigitalInput(PORTB, pin);
        enablePinPullup(PORTB, pin);
        //selectPinInterruptFallingEdge(PORTB, pin);  // readPb() logic change, isr -> polling
    }
    // 3. CLEAR ANY PENDING FLAGs (w1c, pg 670)
    // GPIO_PORTB_ICR_R = PB_MASK; // readPb() logic change, isr -> polling
}

static void initGPIOLED(void)
{
    // 1. ENABLE CLOCK
    enablePort(PORTD);

    // 2. CONFIG DIR, DEN, ODR(0), DR2R
    uint8_t pin;

    for (pin = 0; pin < 4; pin++) {
        selectPinPushPullOutput(PORTD, pin);
    }
    
    GPIO_PORTD_DR2R_R |= PD_MASK;
  
    // 3. CLEAR PORTD0-3 ON INIT
    for (pin = 0; pin < 4; pin++) {
        setPinValue(PORTD, pin, 0);
    }
}

static void initGPIOonboardLED(void)
{
    // 1. ENABLE CLOCK
    enablePort(PORTF);

    // 2. CONFIG DIR, DEN, ODR(0), DR2R
    selectPinPushPullOutput(BLUE_LED);

    GPIO_PORTF_DR2R_R |= PF2_MASK;

    // 3. CLEAR ON INIT
    setPinValue(BLUE_LED, 0);
}