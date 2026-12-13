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

#ifndef UART0_H_
#define UART0_H_

#include <stdint.h>
#include <stdbool.h>

// Software Ring buffer size
// match with shell() caller string size
#define BUFFER_SIZE 64

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

void initUart0(void);
void setUart0BaudRate(uint32_t baudRate, uint32_t fcyc);
void putcUart0(char c);
void putsUart0(const char* str);
char getcUart0(void);
void getsUart0(char* str);

bool kbhitUart0(void);
void printUint(uint32_t val);
void printHex32bit(uint32_t val);
void myUartprintf(const char* fmt, ...);

#endif
