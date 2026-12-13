// Memory manager functions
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
#include "faults.h"     // isPrivileged() debugging
#include "uart0.h"      // putsUart() in sram()
#include "mm.h"

//-----------------------------------------------------------------------------
// Malloc
//-----------------------------------------------------------------------------
typedef struct {
    bool bUsed;
    bool bHead;
    uint8_t tcbIndex;
} BLOCK_META;

#define BlockCount512	16
#define BlockCount1024	24

static BLOCK_META pool512[16];	// MPU Region 0(O/S), Region 1, total 8kiB
static BLOCK_META pool1024[24]; // MPU Region 2, 3, 4, total 24kiB

//-----------------------------------------------------------------------------
// MPU REGISTER & ATTR CONSTANT
//-----------------------------------------------------------------------------
#define MPU_ATTR_ENABLE		(1U << 0)
#define MPU_ATTR_XN		    (1U << 28)  // XN

// Access Permission (AP)
#define MPU_AP_PRIV_RW_USER_NO	(1U << 24)  // Privileged-RW, Unp-No Access
#define MPU_AP_FULL_ACCESS	    (3U << 24)  // Privileged-RW, Unp-RW

// Size in Byte
#define MPU_SIZE_4KB		(11U << 1)  // pool512 x8 Size
#define MPU_SIZE_8KB		(12U << 1)  // pool1024 x8 Size
#define MPU_SIZE_256KB		(17U << 1)  // Flash
#define MPU_SIZE_512MB		(28U << 1)  // Peripherals

// Region Number
#define SRAM_REGION_0       0  // 0x2000'0000, 4 KiB
#define SRAM_REGION_1       1  // 0x2000'1000, 4 KiB
#define SRAM_REGION_2       2  // 0x2000'2000, 8 KiB
#define SRAM_REGION_3       3  // 0x2000'4000, 8 KiB
#define SRAM_REGION_4       4  // 0x2000'6000, 8 KiB
#define FLASH_REGION        5  // 0x0000'0000, 256 KiB
#define PERIPHERAL_REGION   6  // 0x4000'0000, 512 MB

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

// REQUIRED: modify cmd file or add #pragma DATA_SECTION to allocate memory for stack
// -> .cmd modified

// REQUIRED: add code to initialize the memory manager
void initMemoryManager(void)
{
    uint8_t i;

    // 1. Region 0[0]: MSP 0x2000'0000
    pool512[0].bUsed = 1;
    pool512[0].bHead = 1;
    pool512[0].tcbIndex = 0xFF;
    //    Region 0[1~7]: O/S 0x2000'0200
    pool512[1].bUsed = 1;
    pool512[1].bHead = 1;
    pool512[1].tcbIndex = 0xFF;
    for (i = 2; i < 8; i++) {
        pool512[i].bUsed = 1;
        pool512[i].bHead = 0;
        pool512[i].tcbIndex = 0xFF;
    }

    // 2. Rest zero
    for (i = 8; i < BlockCount512; i++) {
        pool512[i].bUsed = 0;
        pool512[i].bHead = 0;
        pool512[i].tcbIndex = 0xFF;
    }
    for (i = 0; i < BlockCount1024; i++) {
        pool1024[i].bUsed = 0;
        pool1024[i].bHead = 0;
        pool1024[i].tcbIndex = 0xFF;
    }
}

// REQUIRED: initialize MPU here
void initMpu(void)
{
    // REQUIRED: call your MPU functions here
    allowFlashAccess(); // Configure MPU apertrue and regions
    allowPeripheralAccess();
    setupSramAccess();

    NVIC_MPU_CTRL_R = (NVIC_MPU_CTRL_PRIVDEFEN | NVIC_MPU_CTRL_ENABLE);
    // Mem Barrier instruction
    // dsb (data sync barrier): pause CPU until memory write on h/w
    // isb (instruction sync barrier): flush pre-fetch inst.
    __asm("	dsb\n isb\n");
}

void disableMPU(void)
{
    // dmb (data mem barrier): have prev instruction finish read/write
    //                         then allow next mem read/write access
    __asm("	dmb\n");
    NVIC_MPU_CTRL_R &= ~NVIC_MPU_CTRL_ENABLE;
    __asm(" dsb\n isb\n");
}

// REQUIRED: add your malloc code here and update the SRD bits for the current thread
// mallocSvc(faults.s) -> SVC #15(kernel.c) -> malloc_from_heap_kernel(mm.c)
void* malloc_from_heap(uint32_t size_in_bytes)
{
    return mallocSvc(size_in_bytes);
}

// called by... createThread() :called in Priv before asp(1)
//              restartThread(): svc
// update pool[] info only. tcb[] info updated in SVC #6
void* malloc_from_heap_kernel(uint32_t size_in_bytes, uint8_t tcbIndex)
{
    if (size_in_bytes == 0 || size_in_bytes > (8 * 1024)) {
        return 0;
    }
    // 1. < 512B request
    int i;
    if (size_in_bytes <= 512) {
        for (i = 8; i < BlockCount512; i++) {
            if (!pool512[i].bUsed) {
                pool512[i].bUsed = 1;
                pool512[i].bHead = 1;
                pool512[i].tcbIndex = tcbIndex;
                return (void*)(0x20000000 + (i * 512));
            } 
        }
        // fall back to pool1024
        size_in_bytes = 1024;
    }
    // 2. >= 1024B reqeust
    uint8_t blockCount = (size_in_bytes + 1023) / 1024;
    
    for (i = 0; i <= (BlockCount1024 - blockCount); i++) {
        // check region boundary, if out of boundary jump to next iteration
        if ((i / 8) != ((i + blockCount - 1) / 8)) {
            continue;
        }    

        bool available = 1;
        int j;
        for (j = 0; j < blockCount; j++) {
            if (pool1024[i + j].bUsed) {
                available = 0;
                break;
            }
        }

        if (available) {
            for (j = 0; j < blockCount; j++) {
                pool1024[i + j].bUsed = 1;
                pool1024[i + j].bHead = (j == 0);
                pool1024[i + j].tcbIndex = tcbIndex;
            }   
            
            return (void*)(0x20002000 + (i * 1024));
        }
    } 
    
    return 0;
}

// REQUIRED: add your free code here and update the SRD bits for the current thread
// free_to_heap -> freeSvc(faults.s) -> SVC #16(kernel.c) -> free_block_kernel(mm.c)
void free_to_heap(void* address_from_malloc)
{
    freeSvc(address_from_malloc);
}

// <- SVC #14 <- killThreadSvc <- shell()
// srd updated in SVC #14
void free_thread_to_heap(uint8_t tcbIndex)
{   
    // Region 0(index 0~7): 0x2000'0000 ~ '1000, used by kernel
    for (int i = 8; i < BlockCount512; i++) {
        if (pool512[i].bUsed && pool512[i].tcbIndex == tcbIndex) {
            pool512[i].bUsed = 0;
            pool512[i].bHead = 0;
            pool512[i].tcbIndex = 0xFF;
        }
    }
    for (int i = 0; i < BlockCount1024; i++) {
        if (pool1024[i].bUsed && pool1024[i].tcbIndex == tcbIndex) {
            pool1024[i].bUsed = 0;
            pool1024[i].bHead = 0;
            pool1024[i].tcbIndex = 0xFF;
        }
    }
}

// currentThread is freeing designated malloc memory after use
uint32_t free_block_kernel(void *address_from_malloc, uint8_t tcbIndex)
{
    uint32_t addr = (uint32_t)address_from_malloc;

    // 1. pool512B
    if (addr >= 0x20001000 && addr < 0x20002000) {
        if ((addr % 512) != 0) return 0;
        uint8_t blockIndex = (addr - 0x20000000) / 512;
        
        if (!pool512[blockIndex].bUsed || !pool512[blockIndex].bHead ||
            pool512[blockIndex].tcbIndex != tcbIndex) {
            return 0;
        }
        // free-ing condition met
        pool512[blockIndex].bUsed = 0;
        pool512[blockIndex].bHead = 0;
        pool512[blockIndex].tcbIndex = 0xFF;

        return 512;
    } // 2. pool1024B
    else if (addr >= 0x20002000 && addr < 0x20008000) { // 0x20008000 - 2^10
        if ((addr % 1024) != 0) return 0;
        uint8_t blockIndex = (addr - 0x20002000) / 1024;

        if (!pool1024[blockIndex].bUsed || !pool1024[blockIndex].bHead ||
            pool1024[blockIndex].tcbIndex != tcbIndex) {
            return 0;
        }
        // free-ing condition met
        pool1024[blockIndex].bUsed = 0;
        pool1024[blockIndex].bHead = 0;
        pool1024[blockIndex].tcbIndex = 0xFF;
        blockIndex++;

        uint32_t blockCount = 1;
        while (blockIndex < BlockCount1024 && pool1024[blockIndex].bUsed && !pool1024[blockIndex].bHead
            && pool1024[blockIndex].tcbIndex == tcbIndex) {
            pool1024[blockIndex].bUsed = 0;
            pool1024[blockIndex].tcbIndex = 0xFF;
            blockIndex++;
            blockCount++;
        }
        return blockCount * 1024;
    }
    
    return 0;
}

// REQUIRED: add your custom MPU functions here (eg to return the srd bits)
//-----------------------------------------------------------------------------
// 1. Flash Access (RWX, Privileged & Unp)
//-----------------------------------------------------------------------------
void allowFlashAccess(void)
{
    NVIC_MPU_NUMBER_R = FLASH_REGION;
    NVIC_MPU_BASE_R = 0x00000000;
    NVIC_MPU_ATTR_R = (MPU_AP_FULL_ACCESS | MPU_SIZE_256KB | MPU_ATTR_ENABLE);
}

//-----------------------------------------------------------------------------
// 2. Peripheral Access (RW, Privileged & Unp)
//-----------------------------------------------------------------------------
void allowPeripheralAccess(void)
{
    NVIC_MPU_NUMBER_R = PERIPHERAL_REGION;
    NVIC_MPU_BASE_R = 0x40000000;
    NVIC_MPU_ATTR_R = (MPU_ATTR_XN | MPU_AP_FULL_ACCESS | MPU_SIZE_512MB | MPU_ATTR_ENABLE);    
}

//-----------------------------------------------------------------------------
// 3. 32 kiB SRAM Access (RW, Privileged & Unp)
//-----------------------------------------------------------------------------
void setupSramAccess(void)
{
    // Region 0: 0x2000'0000, 4 kiB 
    NVIC_MPU_NUMBER_R = SRAM_REGION_0;
    NVIC_MPU_BASE_R = 0x20000000;
    NVIC_MPU_ATTR_R = ((0XFF << 8) | MPU_ATTR_XN | MPU_AP_FULL_ACCESS | MPU_SIZE_4KB | MPU_ATTR_ENABLE); 

    // Region 1: 0x2000'1000, 4 kiB 
    NVIC_MPU_NUMBER_R = SRAM_REGION_1;
    NVIC_MPU_BASE_R = 0x20001000;
    NVIC_MPU_ATTR_R = ((0XFF << 8) | MPU_ATTR_XN | MPU_AP_FULL_ACCESS | MPU_SIZE_4KB | MPU_ATTR_ENABLE); 

    // Region 2: 0x2000'2000, 8 kiB 
    NVIC_MPU_NUMBER_R = SRAM_REGION_2;
    NVIC_MPU_BASE_R = 0x20002000;
    NVIC_MPU_ATTR_R = ((0XFF << 8) | MPU_ATTR_XN | MPU_AP_FULL_ACCESS | MPU_SIZE_8KB | MPU_ATTR_ENABLE); 

    // Region 3: 0x2000'4000, 8 kiB 
    NVIC_MPU_NUMBER_R = SRAM_REGION_3;
    NVIC_MPU_BASE_R = 0x20004000;
    NVIC_MPU_ATTR_R = ((0XFF << 8) | MPU_ATTR_XN | MPU_AP_FULL_ACCESS | MPU_SIZE_8KB | MPU_ATTR_ENABLE); 

    // Region 4: 0x2000'6000, 8 kiB
    NVIC_MPU_NUMBER_R = SRAM_REGION_4;
    NVIC_MPU_BASE_R = 0x20006000;
    NVIC_MPU_ATTR_R = ((0XFF << 8) | MPU_ATTR_XN | MPU_AP_FULL_ACCESS | MPU_SIZE_8KB | MPU_ATTR_ENABLE);
}

//-----------------------------------------------------------------------------
// 4. SRAM ACCESS CLOSED MASK (40 subregion)
//-----------------------------------------------------------------------------
uint64_t createNoSramAccessMask(void)
{
    return 0x000000FFFFFFFFFFULL;
}

//-----------------------------------------------------------------------------
// 5. APPLY ACCESS MASK (40 subregion)
//-----------------------------------------------------------------------------
void applySramAccessMask(uint64_t srdBitMask)
{
    if (!isPrivileged()) {
        putsUart0("ASSERTION FAILED: applySramAccessMask called from unprivileged mode!\r\n");
        while (1);
    }
    uint8_t r;
    for (r = 0; r < 5; r++) {
        uint8_t srd = (srdBitMask >> (r * 8)) & 0XFF;
        NVIC_MPU_NUMBER_R = r;
        // turn off current srd bit[15:8] and write new srd
        NVIC_MPU_ATTR_R = (NVIC_MPU_ATTR_R & ~0x0000FF00) | ((uint32_t)srd << 8);
    }

    // Mem Barrier instruction
    // dsb (data sync barrier): pause CPU until memory write on h/w
    // isb (instruction sync barrier): flush pre-fetch inst.
    __asm("	dsb\n isb\n");
}

//-----------------------------------------------------------------------------
// 6. APPLY ACCESS WINDOW (selected subregion)
//-----------------------------------------------------------------------------
void addSramAccessWindow(uint64_t* srdBitMask, uint32_t* baseAddr, uint32_t size_in_bytes)
{
    uint32_t startAddr = (uint32_t)baseAddr;
    uint32_t endAddr = startAddr + size_in_bytes;
    uint32_t current;

    for (current = startAddr; current < endAddr; ) {
        // Region 0
        if (current < 0x20001000) {
            uint8_t subregion = (current - 0x20000000) / 512;
            *srdBitMask &= ~(1ULL << (0 + subregion));
            current += 512;
        }

        // Region 1
        else if (current < 0x20002000) {
            uint8_t subregion = (current - 0x20001000) / 512;
            *srdBitMask &= ~(1ULL << (8 + subregion));
            current += 512;
        }

        // Region 2, 3, 4
        else if (current < 0x20008000) {
            uint8_t subregion = (current - 0x20002000) / 1024;
            *srdBitMask &= ~(1ULL << (16 + subregion));
            current += 1024;
        }
        else {
            break;
        }
    }
}

void removeSramAccessWindow(uint64_t* srdBitMask, uint32_t* baseAddr, uint32_t size_in_bytes)
{
    uint32_t startAddr = (uint32_t)baseAddr;
    uint32_t endAddr = startAddr + size_in_bytes;
    uint32_t current;

    for (current = startAddr; current < endAddr; ) {
        // Region 0
        if (current < 0x20001000) {
            uint8_t subregion = (current - 0x20000000) / 512;
            *srdBitMask |= (1ULL << (0 + subregion));
            current += 512;
        }

        // Region 1
        else if (current < 0x20002000) {
            uint8_t subregion = (current - 0x20001000) / 512;
            *srdBitMask |= (1ULL << (8 + subregion));
            current += 512;
        }

        // Region 2, 3, 4
        else if (current < 0x20008000) {
            uint8_t subregion = (current - 0x20002000) / 1024;
            *srdBitMask |= (1ULL << (16 + subregion));
            current += 1024;
        }
        else {
            break;
        }
    }

}

//-----------------------------------------------------------------------------
// 6.  (selected subregion)
//-----------------------------------------------------------------------------
void setSramAccessWindow(uint32_t *baseAddr, uint32_t size_in_bytes)
{
    uint64_t mask = createNoSramAccessMask();

    addSramAccessWindow(&mask, baseAddr, size_in_bytes);

    applySramAccessMask(mask);
}
