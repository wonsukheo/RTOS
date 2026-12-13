// Shell functions
// J Losh

// Student Name: WON(Brian) HEO, 11/2026

//-----------------------------------------------------------------------------
// Hardware Target
//-----------------------------------------------------------------------------

// Target uC:       TM4C123GH6PM
// System Clock:    40 MHz

#ifndef SHELL_H_
#define SHELL_H_

//-----------------------------------------------------------------------------
// Device includes, defines, and assembler directives
//-----------------------------------------------------------------------------
#include <stdint.h>
#include <stdbool.h>

#include "faults.h"
#include "commandTerminalInterface.h"    // USER_DATA

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

void shell(void);
void help(void);
bool isBackground(USER_DATA* data);
void ps(void);
void ipcs(void);
void kill(uint32_t pid);
void pkill(const char* pname);
void pidof(const char* pname);
void pi(bool onOff);
void preempt(bool onOff);
void sched(bool prioRR);

#endif
