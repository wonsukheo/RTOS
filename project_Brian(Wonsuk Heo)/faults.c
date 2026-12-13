// Faults functions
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
#include "tm4c123gh6pm.h"
#include "faults.h"
#include "kernel.h"
#include "uart0.h"

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

// REQUIRED: If these were written in assembly
//           add a faults.s file

// REQUIRED: code this function
// REQUIRED: add hooks to exception handlers in startup ccs file
void initFaultHandlers(void)
{   
    // 16-MPU, 17-BUS, 18-USAGE
    NVIC_SYS_HND_CTRL_R |= (1 << 16) | (1 << 17) | (1 << 18);

    // Enable Unaligned access trap enable(bit 3) and Divide-by-Zero trap (bit 4)
    NVIC_CFG_CTRL_R |= (1 << 3) | (1 << 4);
}

void printStackDump(uint32_t* p)
{
    myUartprintf(" R0 : %x  R1 : %x  R2 : %x  R3 : %x\r\n"
                 " R12: %x  LR : %x  PC : %x  xPSR: %x\r\n\n",
                 p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
}

uint32_t getInstructionSize(uint32_t PCreg)
{
    // Thumb opcode(bit 0) maks with 0, access 2 Bytes only
    uint16_t opcode = *(uint16_t*)(PCreg & ~1);
    uint16_t upper5 = (opcode >> 11) & 0x1F;

    // if upper5 == { 11101, 11110, 11111}, then 32 bits
    switch (upper5) {
        case 0x1D:      // Fall thru
        case 0x1E:
        case 0x1F:
            return 4;
        default:
            return 2;
    }
}

// REQUIRED: code this function
void mpuFaultIsr(void)
{
    uint32_t* psp = getPsp();
    uint32_t* msp = getMsp();
    uint32_t faultStat = NVIC_FAULT_STAT_R;

    myUartprintf("\r\nMPU fault in thread PID: %x\r\n"
                 "MSP: %x\tPSP: %x\r\n"
                 "FaultStat (Mem[7:0]): %x\r\n"
                 "Offending Instruction Addr: %x\r\n",
                 getCurrentTaskPid(), (uint32_t)msp, (uint32_t)psp, 
                 faultStat & 0xFF, psp[6]);

    // data access violation, DERR
    if (faultStat & (1 << 1)) {         // DERR
        if (faultStat & (1 << 7)) {     // MMARV
            myUartprintf("Offending Data Addr: %x\r\n", NVIC_MM_ADDR_R);
        }
    }
    printStackDump(psp);

    // Clear MemManage status flags (W1C) and MEMP pending bit (bit 13, p173)
    NVIC_FAULT_STAT_R = faultStat & 0xFF;
    NVIC_SYS_HND_CTRL_R &= ~(1 << 13);
    
    // Kill faulting thread and PendSV to resume RTOS
    killCurrentTaskFromFault();     // kernel.c
}   

// REQUIRED: code this function
void hardFaultIsr(void)
{
    uint32_t* psp = getPsp();
    uint32_t* msp = getMsp();

    myUartprintf("\r\nHard fault in thread PID: %x\r\n"
                 "MSP: %x\tPSP: %x\r\n"
                 "HFaultStat[31:0]: %x\r\n"
                 "FaultStat[31:0]: %x\r\n"
                 "Offending Instruction Addr: %x\r\n"
                 "Offending Opcode: %x\r\n",
                 getCurrentTaskPid(), (uint32_t)msp, (uint32_t)psp,
                 NVIC_HFAULT_STAT_R, NVIC_FAULT_STAT_R,
                 psp[6], *(uint16_t*)(psp[6] & ~1));

    printStackDump(psp);

    // Clear Status Flags (W1C)
    NVIC_HFAULT_STAT_R = NVIC_HFAULT_STAT_R;
    NVIC_FAULT_STAT_R = NVIC_FAULT_STAT_R;

    // unexpected path, stop RTOS
    while (1);
}

// REQUIRED: code this function
void busFaultIsr(void)
{
    uint32_t* psp = getPsp();
    uint32_t* msp = getMsp();
    uint32_t faultStat = NVIC_FAULT_STAT_R;

    myUartprintf("\r\nBus fault in thread PID: %x\r\n"
                 "MSP: %x\tPSP: %x\r\n"
                 "FaultStat (Bus[15:8]): %x\r\n"
                 "Offending Instruction Addr: %x\r\n",
                 getCurrentTaskPid(), (uint32_t)msp, (uint32_t)psp,
                 faultStat & 0xFF00, psp[6]);

    // Valid Bus Fault Address Register (BFARV, bit 15)
    if (faultStat & (1 << 15)) {
        myUartprintf("Offending Data Addr: %x\r\n", NVIC_FAULT_ADDR_R);
    }
    printStackDump(psp);

    // Clear BusFault flags (W1C) and BUS fault pending bit (bit 14, p173)
    NVIC_FAULT_STAT_R = faultStat & 0xFF00;
    NVIC_SYS_HND_CTRL_R &= ~(1 << 14);

    // Kill faulting thread and PendSV to resume RTOS
    killCurrentTaskFromFault();
}

// REQUIRED: code this function
void usageFaultIsr(void)
{
    uint32_t* psp = getPsp();
    uint32_t* msp = getMsp();
    uint32_t faultStat = NVIC_FAULT_STAT_R;

    myUartprintf("\r\nUsage fault in thread PID: %x\r\n"
                 "MSP: %x\tPSP: %x\r\n"
                 "FaultStat (Usage[31:16]): %x\r\n"
                 "Offending Instruction Addr: %x\r\n",
                 getCurrentTaskPid(), (uint32_t)msp, (uint32_t)psp,
                 faultStat & 0xFFFF0000, psp[6]);

    printStackDump(psp);
    
    // Clear Usage Fault flags (W1C), and USAGEP pending bit (bit 12)
    NVIC_FAULT_STAT_R = 0xFFFF0000;
    NVIC_SYS_HND_CTRL_R &= ~(1 << 12);

    // Kill faulting thread and PendSV to resume RTOS
    killCurrentTaskFromFault();
}
