#include <stdint.h>
#include <stdbool.h>

#include "tm4c123gh6pm.h"
#include "clock.h"
#include "rtos.h"
#include "rtos_start.h"
#include "rtos_mem.h"
#include "shell.h"
#include "uart0.h"
#include "gpio.h"
#include "commandTerminalInterface.h"

// System Control Block(SCB) Registers
#define PID 1
#define STACK_TOP 0X20008000

#define PF3_MASK 0X00000008 // GREEN_LED
#define PF2_MASK 0X00000004 // BLUE_LED
#define PF1_MASK 0X00000002 // RED_LED

int main(void) 
{
    initSystemClockTo40Mhz();
    
    initGPIO();		// PortB- PushButton, PortD- LED, PortF- on board LED
    initUart0();
    initHandler();

    initPool();		// Heap pools
    
    allowFlashAccess(); // Configure MPU apertrue and regions
    allowPeripheralAccess();
    setupSramAccess();
    enableMPU();
    			// launch thread (PSP)
    launchThread(STACK_TOP, gpioStart);
			// does not execute
    shell();

    putsUart0("out of shell process\r\n");
    while(true);

    return 0;
}

void gpioStart(void)
{
    putsUart0("RTOS memory && Fault Test Ready\r\n\n");

    while (true) {          // gpio-pb-exception polling
        uint8_t button = getPressedButton();

        if (button) {
            if ((button & (1 << 0)) && (button & (1 << 6))) {
                Sram_Access_Restricted_Test();  // PB0 + PB6: SramRestrictedTest
            }
            else if (button & (1 << 0)) {    // PB0: Bus fault
                triggerBusFault();
            }
            else if (button & (1 << 1)) {    // PB1: Usage fault
                triggerUsageFault();
            } 
            else if (button & (1 << 2)) {    // PB2: MPU Data fault
                triggerMPUDataFault();
            }
            else if (button & (1 << 3)) {    // PB3: MPU Instruction fault
                triggerMPUInstFault();
            }
            else if (button & (1 << 4)) {
                triggerPendSV();         // PB4: PendSV
            }
            else if (button & (1 << 5)) {
                triggerHardFault();      // PB5: Hard Fault
            }
            else if (button & (1 << 6)) {
                Sram_Access_All_Test();
            }
        }
    }
        return;
}

void yield(void)
{

}

void initHandler(void)
{
    // 16-MPU, 17-Bus, 18- Usage 
    NVIC_SYS_HND_CTRL_R |= (1 << 16) | (1 << 17) | (1 << 18);
    
    // unaligned access trap enable
    NVIC_CFG_CTRL_R |= 1 << 3;
}

void printStackDump(uint32_t* pStack)
{
    putsUart0(" R0 : "); printHex32bit(*pStack);
    putsUart0(" R1 : "); printHex32bit(*++pStack);
    putsUart0(" R2 : "); printHex32bit(*++pStack);
    putsUart0(" R3 : "); printHex32bit(*++pStack);
    putsUart0(" R12 : "); printHex32bit(*++pStack);
    putsUart0("\r\n");
    
    putsUart0(" LR : "); printHex32bit(*++pStack);
    putsUart0(" PC : "); printHex32bit(*++pStack);
    putsUart0(" xPSR : "); printHex32bit(*++pStack);
    putsUart0("\r\n\n");
}

uint32_t getInstructionSize(uint32_t PCreg)
{
    // Thumb opcode(bit0) mask with 0, so access 2byte only
    uint16_t opcode = *((uint16_t*)(PCreg & ~1));
    
    uint16_t upper5 = (opcode >> 11) & 0x1F;
    
    // if (upper5 bits == 11101, 11110, 11111) then 32bit
    switch (upper5) {
        case 0x1D:
        case 0x1E:
        case 0x1F:		//fall thru
            return 4;
        default:
            return 2;
    }
}

// --------------------------------------------
// BUS FAULT (PB0): access unclocked gpio port 
// --------------------------------------------
void triggerBusFault(void)
{
    volatile uint32_t* unclocked_port = (volatile uint32_t*)0x400063FC;

    volatile uint32_t error = *unclocked_port;
}

void BusFault_Handler(void)
{
    uint32_t* psp = getPsp();
    uint32_t* msp = getMsp();

    putsUart0("Bus fault in thread PID: ");
    printUint(PID);
    putsUart0("\r\nMSP: ");

    printHex32bit((uint32_t)msp); 
    putsUart0("\tPSP: ");
    printHex32bit((uint32_t)psp); 
    putsUart0("\r\nFaultStat (Bus[15:8]): ");
    printHex32bit(NVIC_FAULT_STAT_R & 0xFF00);
    putsUart0("\r\n");

    printStackDump(psp);

    // Clear Bus fault flag (w1c)
    NVIC_FAULT_STAT_R = 0xFF00;

    // sync exception, jump to next instruction
    psp[6] += getInstructionSize(psp[6]);
}

// --------------------------------------------
// USAGE FAULT (PB1): access unaligned memory 
// --------------------------------------------
void triggerUsageFault(void)
{
    // 32bit data type, but 2000.0101 addr, 4 memory banks are not in same row
    volatile uint32_t* unaligned_ptr = (volatile uint32_t*)0x20000101;
    
    volatile uint32_t error = *unaligned_ptr; 
}

void UsageFault_Handler(void)
{
    uint32_t* psp = getPsp();
    uint32_t* msp = getMsp();

    putsUart0("Usage fault in thread PID: "); 
    printUint(PID);

    putsUart0("\r\nMSP: ");
    printHex32bit((uint32_t)msp); 
    putsUart0("\tPSP: ");
    printHex32bit((uint32_t)psp); 
    putsUart0("\r\nFaultStat (Usage[31:16]): ");
    printHex32bit(NVIC_FAULT_STAT_R & 0xFFFF0000);
    putsUart0("\r\n");

    printStackDump(psp);
    
    // Clear Usage Fault flags (W1C)
    NVIC_FAULT_STAT_R = 0xFFFF0000;

    // sync exception, jump to next instruction
    psp[6] += getInstructionSize(psp[6]);
}

// --------------------------------------------
// MPU DATA FAULT (PB2): Unprivileged || subregion OFF
//     INSTRUCTION FAULT (PB3): XN region de-ref as function ptr
// --------------------------------------------
void triggerMPUDataFault(void) 
{ 
    setUnprivilegedMode();

    volatile uint32_t* restricted_sram = (volatile uint32_t*)0x20005000;    // REGION 3: srd(1)

    *restricted_sram = 0x11111111;
}

void triggerMPUInstFault(void)
{
    // Enable Subregion 4 of Region 4 (0x20007000 - 0x200073FF) by clearing SRD bit 4
    NVIC_MPU_NUMBER_R = SRAM_REGION_4;
    NVIC_MPU_ATTR_R &= ~(1 << (8 + 4)); 
    __asm("    isb\n    dsb\n");

    // thumb bit(bit 0) keep it to 1
    void (*eXecuteNever)(void) = (void (*)(void))0x20007001;                // REGION 4: srd(0)
    eXecuteNever();
}

void MPU_Handler(void)
{
    uint32_t* psp = getPsp();
    uint32_t* msp = getMsp();
    
    putsUart0("MPU fault in thread PID: ");
    printUint(PID);
    putsUart0("\r\nMSP: ");
    printHex32bit((uint32_t)msp); 
    putsUart0("\tPSP: ");
    printHex32bit((uint32_t)psp); 
    putsUart0("\r\nFaultStat (Mem[7:0]): ");
    printHex32bit((uint32_t)NVIC_FAULT_STAT_R & 0xFF);
    putsUart0("\r\nOffending Instruction Addr: ");
    printHex32bit(psp[6]);

    // 1. data access violation, DERR
    if (NVIC_FAULT_STAT_R & (1 << 1)) {	    // DERR
        if (NVIC_FAULT_STAT_R & (1 << 7)) {     // MMARV
            putsUart0("\r\nOffending Data Addr: ");
            printHex32bit((uint32_t)NVIC_MM_ADDR_R); 
            putsUart0("\r\n");
        }

        setPrivilegedMode();
   
        psp[6] += getInstructionSize(psp[6]);	//sync fault
    }

    // 2. instruction access violation, IERR
    if (NVIC_FAULT_STAT_R & 1) {
        psp[6] = psp[5];
    }

    printStackDump(psp);

    // MPU pending(MEMP) clear pg173
    NVIC_SYS_HND_CTRL_R &= ~(1 << 13);

    // pendSV trigger
    NVIC_INT_CTRL_R |= (1 << 28);
}

// --------------------------------------------
// pendSV (PB4): access unclocked gpio port 
// --------------------------------------------
void triggerPendSV(void)
{
    NVIC_INT_CTRL_R |= (1 << 28);	// PENDSET (1)
}

void PendSV_Handler(void)
{
    uint32_t* psp = getPsp();
    uint32_t* msp = getMsp();

    putsUart0("pendSV in thread PID: ");
    printUint(PID); 
    putsUart0("\r\n");

    // MPU DERR or IERR (0011)
    if (NVIC_FAULT_STAT_R & 0x03) {	
        NVIC_FAULT_STAT_R = 0x03;	// Write 1 to clear
        putsUart0("Memory protection called pendSV handler\r\n"); 
    }

    putsUart0("MSP: ");
    printHex32bit((uint32_t)msp); 
    putsUart0("\tPSP: ");
    printHex32bit((uint32_t)psp); 
    putsUart0("\r\n");
    
    printStackDump(psp);		// async exception

    setPrivilegedMode();
}

// --------------------------------------------
// Hard Fault (PB5): UsageFault OFF -> unaligned access -> escalate to hf
// --------------------------------------------
void triggerHardFault(void)
{
    NVIC_SYS_HND_CTRL_R &= ~(1 << 18);

    volatile uint32_t* unaligned = (volatile uint32_t*)0x20000101;
    volatile uint32_t error = *unaligned;
}

void HardFault_Handler(void)
{
    uint32_t* psp = getPsp();
    uint32_t* msp = getMsp();

    putsUart0("Hard fault in thread PID: ");
    printUint(PID);
    putsUart0("\r\nMSP: ");
    printHex32bit((uint32_t)msp); 
    putsUart0("\tPSP: ");
    printHex32bit((uint32_t)psp); 
    putsUart0("\r\nHFaultStat[31:0]: ");
    printHex32bit(NVIC_HFAULT_STAT_R); 

    putsUart0("\r\nFaultStat[31:0]: ");
    printHex32bit(NVIC_FAULT_STAT_R); 

    putsUart0("\r\n\nOffending Instruction Addr: ");
    printHex32bit(psp[6]);
    putsUart0("\r\nOffending Opcode: ");
    printHex32bit(*(uint16_t*)(psp[6] & ~1)); 
    putsUart0("\r\n");

    printStackDump(psp);
    
    // Clear status flags (W1C)
    NVIC_HFAULT_STAT_R = NVIC_HFAULT_STAT_R;
    NVIC_FAULT_STAT_R = NVIC_FAULT_STAT_R;

    // UsageFault back ON
    NVIC_SYS_HND_CTRL_R |= (1 << 18);

    // sync jump
    psp[6] += getInstructionSize(psp[6]);
}

// --------------------------------------------
// SRAM ACCESS (PB6): 
// --------------------------------------------
void Sram_Access_All_Test(void)
{
    putsUart0("Testing SRAM Access (All) \r\n");
    
    // 1. Open access to entire 32 kiB SRAM
    setSramAccessWindow((uint32_t*)0x20000000, 32768);
    putsUart0("1. open SubRegion on entire SRAM. \r\n");

    setUnprivilegedMode();
    putsUart0("2. go unPrivileged. \r\n");

    // 2. Test Flash access (read)
    volatile uint32_t flashReadValue = *(volatile uint32_t*)0x00000000;
    putsUart0("3. Test Flash Access(read): *0x0000'0000. \r\n");

    // 3. Test SRAM access (r/w variable)
    volatile uint32_t* sramVariable = (volatile uint32_t*)0x20003000;
    *sramVariable = 0xDEADBEEF;
    putsUart0("4. Test SRAM read/write: *0x2000'3000 = \"0xDEADBEFF\". \r\n");

    if (*sramVariable == 0xDEADBEEF) {
        putsUart0("5. Verify: *0x2000'3000 = ");
        printHex32bit(*sramVariable);

        putsUart0("\r\n6. go Privileged by triggering SVC_Handler \r\n");
        putsUart0("\r\nUnprivileged SRAM & Flash Access Succeed\r\n");
    }
    // 5. Revert privilege
    __asm("    svc #0\n");
}
// --------------------------------------------
// SRAM RESTRICTED ACCESS (PB0 + PB6):
// --------------------------------------------
void Sram_Access_Restricted_Test(void)
{
    putsUart0("\r\n--- SRAM Access (Restricted) Test Start ---\r\n");
    // 1. malloc(1024), expected 0x2000'2000 - 0x2000'2200
    uint32_t* p = (uint32_t*)malloc_from_heap(1024);

    if (p == 0) {
        putsUart0("malloc_from_heap failed!\r\n");
        return;
    }
    putsUart0("1. Allocated 1024B at: ");
    printHex32bit((uint32_t)p);
    putsUart0("  (Expected: 0x2000'2000 - 0x2000'2200)\r\n");

    // 2. set window open for p
    setSramAccessWindow(p, 1024);
    putsUart0("2. setSramAccessWindowAccess(p).\r\n");

    // 3. write in Privileged Mode and verify
    *p = 0xDEADBEEF;
    if (*p == 0xDEADBEEF) {
        putsUart0("3. Test de-ref pointer and write: *0x2000'2000 = \"0xDEADBEFF\". \r\n");
        putsUart0("4. Verify: *p = ");
        printHex32bit(*p);
    }

    // 4. go unPrivileged
    setUnprivilegedMode();
    putsUart0("\r\n5. go unPrivileged.");

    // Read flash
    putsUart0("\r\n6. Test access flash: *(0x0000'0000).");
    volatile uint32_t flashVal = *(volatile uint32_t*)0x00000000;

    putsUart0("\r\n6. Test access r/w from Peripheral: toggle on-board LED. \r\n");
    // R/W Peripherals (Toggle Port F On-Board LED)
    GREEN_LED_BBADDR = 1;
    GREEN_LED_BBADDR = 0;

    // R/W allocated buffer
    putsUart0("7. Test access r/w SRAM: *0x2000'2000 = \"0x11223344\". \r\n");
    *p = 0x11223344;
    if (*p == 0x11223344) {
        putsUart0("8. Verify: *p = ");
        printHex32bit(*p);
        putsUart0("\r\nUnprivileged Flash, Peripheral, and SRAM (*p) Access Succeeded.\r\n");
    }

    putsUart0("\r\n9. go Privileged via SVC_Handler before free heap.");
    // 5. Elevate to Privileged mode via SVC so we can free heap safely
    __asm("    svc #0\n");

    // 6. Free the memory
    free_to_heap((void*)p);

    // 7. Close MPU window
    putsUart0("\r\n10. close Subregion except init thread(0x20007C00). \r\n");
    uint64_t mask = createNoSramAccessMask();
    addSramAccessWindow(&mask, (uint32_t*)0x20007C00, 1024);
    applySramAccessMask(mask);

    // expect mpu fault
    putsUart0("11. go unPrivileged and de-ref SRAM ptr and write. \r\n");
    putsUart0("\t expect MPU_data_Fault. \r\n");
    setUnprivilegedMode();
    *p = 0xDEADBEEF;

    // 8. Out-of-range SRAM access test, expect mpu fault
    putsUart0("10. Accessing out-of-range SRAM (expect MPU fault)...\r\n");
    setUnprivilegedMode();
    volatile uint32_t* outOfRange = (volatile uint32_t*)0x20004000;
    *outOfRange = 0x55555555;

    putsUart0("   Returned safely from out-of-range MPU fault.\r\n");
    putsUart0("--- SRAM Access (Restricted) Test Complete ---\r\n\n");
}
