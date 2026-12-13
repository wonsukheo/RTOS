// Memory manager functions
// J Losh

// Student Name: WON(Brian) HEO, 11/2026

//-----------------------------------------------------------------------------
// Hardware Target
//-----------------------------------------------------------------------------

// Target uC:       TM4C123GH6PM
// System Clock:    40 MHz

#ifndef MM_H_
#define MM_H_

//-----------------------------------------------------------------------------
// Device includes, defines, and assembler directives
//-----------------------------------------------------------------------------

#include <stdint.h>

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

void initMemoryManager(void);
void initMpu(void);
void disableMPU(void);

void* malloc_from_heap(uint32_t size_in_bytes);
void* malloc_from_heap_kernel(uint32_t size_in_bytes, uint8_t tcbIndex);
void free_to_heap(void *address_from_malloc);
void free_thread_to_heap(uint8_t tcbIndex);
uint32_t free_block_kernel(void *address_from_malloc, uint8_t tcbIndex);

void allowFlashAccess(void);
void allowPeripheralAccess(void);
void setupSramAccess(void);
uint64_t createNoSramAccessMask(void);
void applySramAccessMask(uint64_t srdBitMask);
void addSramAccessWindow(uint64_t* srdBitMask, uint32_t* baseAddr, uint32_t size_in_bytes);
void removeSramAccessWindow(uint64_t* srdBitMask, uint32_t* baseAddr, uint32_t size_in_bytes);
void setSramAccessWindow(uint32_t *baseAddr, uint32_t size_in_bytes);

#endif
