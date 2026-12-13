#include "rtos_mem.h"
#include "tm4c123gh6pm.h"

typedef struct {
    bool bUsed;
    bool bHead;
    uint8_t pid;
} BLOCK_META;

//-----------------------------------------------------------------------------
// MPU REGISTER & ATTR CONSTANT
//-----------------------------------------------------------------------------
#define MPU_ATTR_ENABLE		(1U << 0)
#define MPU_ATTR_XN		(1U << 28)  // XN

// Access Permission (AP)
#define MPU_AP_PRIV_RW_USER_NO	(1U << 24)  // Privileged-RW, Unp-No Access
#define MPU_AP_FULL_ACCESS	(3U << 24)  // Privileged-RW, Unp-RW

// Size in Byte
#define MPU_SIZE_4KB		(11U << 1)  // pool512 Region
#define MPU_SIZE_8KB		(12U << 1)  // pool1024 Region
#define MPU_SIZE_256KB		(17U << 1)  // Flash
#define MPU_SIZE_512MB		(28U << 1)  // Peripherals

//-----------------------------------------------------------------------------
// Malloc
//-----------------------------------------------------------------------------
#define BlockCount512	16
#define BlockCount1024	24

static BLOCK_META pool512[16];	// MPU Region 0(O/S), Region 1, total 8kiB
static BLOCK_META pool1024[24]; // MPU Region 2, 3, 4, total 24kiB

void initPool(void)
{
    // 1. zero reset block array
    uint8_t i;
    for (i = 0; i < BlockCount512; i++) {
        pool512[i].bUsed = 0;
        pool512[i].bHead = 0;
    }

    for (i = 0; i < BlockCount1024; i++) {
        pool1024[i].bUsed = 0;
        pool1024[i].bHead = 0;
    }
    
    // 2. Region 0[0]: MSP 0x2000'0000
    pool512[0].bUsed = 1;
    pool512[0].bHead = 1;
    
    //    Region 0[1~7]: O/S 0x2000'0200
    pool512[1].bUsed = 1;
    pool512[1].bHead = 1;
     
    for (i = 2; i < 8; i++) {
        pool512[i].bUsed = 1;
    }

    // ON-BOOT thread reserved 0x20007C00
    pool1024[23].bUsed = 1;
    pool1024[23].bHead = 1;
}

void* malloc_from_heap(int size_in_bytes)
{
    if (size_in_bytes <= 0 || size_in_bytes > (8 * 1024)) {
        return 0;
    }

    int i;
    // 1. < 512B request
    if (size_in_bytes <= 512) {

        for (i = 8; i < BlockCount512; i++) {
            if (!pool512[i].bUsed) {
                pool512[i].bUsed = 1;
                pool512[i].bHead = 1;
 
                return (void*)(0x20000000 + (i * 512));
            } 
        }
        // fall back to pool1024
        size_in_bytes = 1024;
    }

    // 2. >= 1024B reqeust
    uint8_t blockCount = (size_in_bytes + 1023) / 1024;
    
    for (i = 0; i < (BlockCount1024 - blockCount); i++) {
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
            }   
            return (void*)(0x20002000 + (i * 1024));
        }
    } 
    
    return 0;
}

void free_to_heap(void *p)
{
    uint32_t addr = (uint32_t)p;

    // 1. pool512B
    if (addr >= 0x20001000 && addr < 0x20002000) {
        uint8_t blockIndex = (addr - 0x20000000) / 512;
        
        if (!pool512[blockIndex].bUsed || !pool512[blockIndex].bHead) {
            return;
        }
        // free-ing condition met
        pool512[blockIndex].bUsed = 0;
        pool512[blockIndex].bHead = 0;

        blockIndex++;
        while (blockIndex < BlockCount512 && pool512[blockIndex].bUsed && !pool512[blockIndex].bHead) {
            pool512[blockIndex].bUsed = 0;
            blockIndex++;
        }
    } 
    // 2. pool1024B
    else if (addr >= 0x20002000 && addr < 0x20007C00) { // 0x20008000 - 2^10
        uint8_t blockIndex = (addr - 0x20002000) / 1024;
    
        if (!pool1024[blockIndex].bUsed || !pool1024[blockIndex].bHead) {
            return;
        }
        // free-ing condition met
        pool1024[blockIndex].bUsed = 0;
        pool1024[blockIndex].bHead = 0;

        blockIndex++;

        // BlockCount1024 - 1 due to boot up thread
        while (blockIndex < BlockCount1024 - 1 && pool1024[blockIndex].bUsed && !pool1024[blockIndex].bHead) {
            pool1024[blockIndex].bUsed = 0;
            blockIndex++;
        }
    }
}

//-----------------------------------------------------------------------------
// 0. MPU ENABLE/ DISABLE
//-----------------------------------------------------------------------------
void enableMPU(void)
{
    NVIC_MPU_CTRL_R = (NVIC_MPU_CTRL_PRIVDEFEN | NVIC_MPU_CTRL_ENABLE);
    __asm("	isb\n	dsb\n");
}

void disableMPU(void)
{
    __asm("	dmb\n");
    NVIC_MPU_CTRL_R &= ~NVIC_MPU_CTRL_ENABLE;
}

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
    // SubRegion 7: 0x2000'7FFF - 0x2000'7C00 is turned ON for init thread
    NVIC_MPU_NUMBER_R = SRAM_REGION_4;
    NVIC_MPU_BASE_R = 0x20006000;
    NVIC_MPU_ATTR_R = ((0X7F << 8) | MPU_ATTR_XN | MPU_AP_FULL_ACCESS | MPU_SIZE_8KB | MPU_ATTR_ENABLE);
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

    __asm("	isb\n	dsb\n");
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

//-----------------------------------------------------------------------------
// 6.  (selected subregion)
//-----------------------------------------------------------------------------
void setSramAccessWindow(uint32_t *baseAddr, uint32_t size_in_bytes)
{
    uint64_t mask = createNoSramAccessMask();
    
    addSramAccessWindow(&mask, baseAddr, size_in_bytes);
    
    // Keep thread stack (0x20007C00 - 0x20007FFF) accessible
    addSramAccessWindow(&mask, (uint32_t*)0x20007C00, 1024);

    applySramAccessMask(mask);
}
