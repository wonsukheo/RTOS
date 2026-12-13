#ifndef RTOS_MEM_H_
#define RTOS_MEM_H_

#include <stdint.h>
#include <stdbool.h>

// Region Number
#define SRAM_REGION_0       0  // 0x2000'0000, 4 KiB
#define SRAM_REGION_1       1  // 0x2000'1000, 4 KiB
#define SRAM_REGION_2       2  // 0x2000'2000, 8 KiB
#define SRAM_REGION_3       3  // 0x2000'4000, 8 KiB
#define SRAM_REGION_4       4  // 0x2000'6000, 8 KiB
#define FLASH_REGION        5  // 0x0000'0000, 256 KiB
#define PERIPHERAL_REGION   6  // 0x4000'0000, 512 MB

void initPool(void);
void* malloc_from_heap(int size_in_bytes);
void free_to_heap(void *p);

void enableMPU(void);
void disableMPU(void);
void allowFlashAccess(void);
void allowPeripheralAccess(void);
void setupSramAccess(void);
uint64_t createNoSramAccessMask(void);
void applySramAccessMask(uint64_t srdBitMask);
void addSramAccessWindow(uint64_t* srdBitMask, uint32_t* baseAddr, uint32_t size_in_bytes);
void setSramAccessWindow(uint32_t *baseAddr, uint32_t size_in_bytes);

#endif
