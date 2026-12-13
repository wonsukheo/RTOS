// UART0
// Embedded I (by Jimmie B Davis) & RTOS (by Jason Losh)

// Student Name: WON(Brian) HEO, 11/2026

//-----------------------------------------------------------------------------
// Hardware Target
//-----------------------------------------------------------------------------

// Target Platform: EK-TM4C123GXL
// Target uC:       TM4C123GH6PM
// System Clock:    40 MHz

// Hardware configuration:
// UART Interface:
//   U0TX (PA1) and U0RX (PA0) are connected to the 2nd controller
//   The USB on the 2nd controller enumerates to an ICDI interface and a virtual COM port

//-----------------------------------------------------------------------------
// Device includes, defines, and assembler directives, Variables
//-----------------------------------------------------------------------------

#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>         // variable argument, for myprintf()
#include "tm4c123gh6pm.h"
#include "uart0.h"
#include "kernel.h"	        // yield()
#include "faults.h"         // getipsr()

// PortA masks
#define UART_TX_MASK 2
#define UART_RX_MASK 1

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

void initUart0(void)
{
    // Enable clocks
    SYSCTL_RCGCUART_R |= SYSCTL_RCGCUART_R0;
    SYSCTL_RCGCGPIO_R |= SYSCTL_RCGCGPIO_R0;
    _delay_cycles(3);

    // Configure UART0 pins
    GPIO_PORTA_DR2R_R |= UART_TX_MASK;                  // set drive strength to 2mA (not needed since default configuration -- for clarity)
    GPIO_PORTA_DEN_R |= UART_TX_MASK | UART_RX_MASK;    // enable digital on UART0 pins
    GPIO_PORTA_AFSEL_R |= UART_TX_MASK | UART_RX_MASK;  // use peripheral to drive PA0, PA1
    GPIO_PORTA_PCTL_R &= ~(GPIO_PCTL_PA1_M | GPIO_PCTL_PA0_M); // clear bits 0-7
    GPIO_PORTA_PCTL_R |= GPIO_PCTL_PA1_U0TX | GPIO_PCTL_PA0_U0RX;
                                                        // select UART0 to drive pins PA0 and PA1: default, added for clarity
    // Configure UART0 to 115200 baud, 8N1 format
    UART0_CTL_R = 0;                                    // turn-off UART0 to allow safe programming
    UART0_CC_R = UART_CC_CS_SYSCLK;                     // use system clock (40 MHz)
    UART0_IBRD_R = 21;                                  // r = 40 MHz / (Nx115.2kHz), set floor(r)=21, where N=16
    UART0_FBRD_R = 45;                                  // round(fract(r)*64)=45
    UART0_LCRH_R = UART_LCRH_WLEN_8 | UART_LCRH_FEN;    // configure for 8N1 w/ 16-level FIFO
    // enable TX, RX, and module
    UART0_CTL_R = UART_CTL_TXE | UART_CTL_RXE | UART_CTL_UARTEN;                                                       
}

// Set baud rate as function of instruction cycle frequency
void setUart0BaudRate(uint32_t baudRate, uint32_t fcyc)
{
    uint32_t divisorTimes128 = (fcyc * 8) / baudRate;   // calculate divisor (r) in units of 1/128,
                                                        // where r = fcyc / 16 * baudRate
    divisorTimes128 += 1;                               // add 1/128 to allow rounding
    UART0_CTL_R = 0;                                    // turn-off UART0 to allow safe programming
    UART0_IBRD_R = divisorTimes128 >> 7;                // set integer value to floor(r)
    UART0_FBRD_R = ((divisorTimes128) >> 1) & 63;       // set fractional value to round(fract(r)*64)
    UART0_LCRH_R = UART_LCRH_WLEN_8 | UART_LCRH_FEN;    // configure for 8N1 w/ 16-level FIFO
    UART0_CTL_R = UART_CTL_TXE | UART_CTL_RXE | UART_CTL_UARTEN;    // turn-on UART0
}

// Cooperative in Thread mode, busy-poll in Handler mode (ISRs)
void putcUart0(char c)
{
    while (UART0_FR_R & UART_FR_TXFF) { // if hw buffer is full, yield()
        if (getIpsr() == 0) {
            yield();
        }
    }               
    UART0_DR_R = c;                     // write character to fifo
}

// Blocking function that writes a string when the UART buffer is not full
void putsUart0(const char* str)
{
    while (*str != '\0')
        putcUart0(*str++);
}

// Returns true if hardware RX FIFO has at least one character
bool kbhitUart0(void)
{
    return !(UART0_FR_R & UART_FR_RXFE);
}

// Caller ensure khbit() is true
char getcUart0(void)
{
    while (UART0_FR_R & UART_FR_RXFE) {
        // Interrupt Program Status Register (p81)
        // return 0 if thread mode
        if (getIpsr() == 0) {
                yield();
        }
    }
    return UART0_DR_R & 0xFF;
}

void getsUart0(char* str)
{
    uint8_t count = 0;
    
    while (true) {
        char c= getcUart0();
        
        if (c == 8 || c == 127) {	// 8-backspace, 127-delete
            if (count > 0) {
                count--;
                putcUart0('\b');	// visualize echo
		        putcUart0(' ');
		        putcUart0('\b');
            }
        } 
        else if (c == 13 || c == 10) { // 10-enter, 13-return
            str[count] = '\0';
            putcUart0('\r');		 // echo
            putcUart0('\n');
            break;			 // end of input, return to shell
        }
        else if (c >= 32) {
            if (count < BUFFER_SIZE - 1) {
                putcUart0(c);        // echo
                str[count++] = c;
            }
        }
    }
}

void printUint(uint32_t val)
{
    char temp[12];  // 2^32 = 4 GB = 10 digits max
    char str[12];
    int i = 0;
    int j = 0;

    if (val == 0) {
        putsUart0("0");
        return;
    }
    while (val > 0) {
        temp[i++] = '0' + (val % 10);
        val /= 10;
    }
    while (i > 0) {
        str[j++] = temp[--i];
    }
    str[j] = '\0';
    putsUart0(str);
}

void printHex32bit(uint32_t val)
{
    static const char hex_chars[] = "0123456789ABCDEF";
    char str[11];   // 0x[8char]\0 == 11 char
    str[0] = '0';
    str[1] = 'x';

    int i;
    for (i = 7; i >= 0; i--) {
        uint8_t highfourbit = (val >> (i * 4) & 0x0F);
        char c = hex_chars[highfourbit];
        str[2 + (7 - i)] = c;
    }
    str[10] = '\0';
    putsUart0(str);
}

// multiple arg function
void myUartprintf(const char* fmt, ...)
{
    va_list args;           // myUartprintf("%c %d, var1, var2, ..")
    va_start(args, fmt);    // args point to var1

    while (*fmt) {
        // A. scan data type "%char"
        if (*fmt == '%' && *(fmt + 1) != '\0') {
            fmt++;
            switch (*fmt) {
                case 's': { // string
                    const char* s = va_arg(args, const char*);
                    putsUart0(s ? s : "(NULL)");
                    break;
                }
                case 'u':   // unsigned
                    printUint(va_arg(args, uint32_t));
                    break;
                case 'd': { // int
                    int32_t val = va_arg(args, int32_t);
                    if (val < 0) {
                        putcUart0('-');
                        printUint((uint32_t)(-(val + 1)) + 1);  // 2's complement
                    } else {
                        printUint((uint32_t)val);
                    }
                    break;
                }
                case 'x':   // hex
                    printHex32bit(va_arg(args, uint32_t));
                    break;
                case 'c':   // char
                    putcUart0((char)va_arg(args, int));
                    break;
                case '%':   // %% (cpu %)
                    putcUart0('%');
                    break;
                default:
                    putcUart0('%');
                    putcUart0(*fmt);
                    break;
            }
        }   else {
            putcUart0(*fmt); // no type %
        }
        fmt++;
    }

    va_end(args);
}