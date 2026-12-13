// Kernel functions
// J Losh

// Student Name: WON(Brian) HEO, 11/2026

//-----------------------------------------------------------------------------
// Hardware Target
//-----------------------------------------------------------------------------

// Target uC:       TM4C123GH6PM
// System Clock:    40 MHz

#ifndef KERNEL_H_
#define KERNEL_H_

//-----------------------------------------------------------------------------
// Device includes, defines, and assembler directives
//-----------------------------------------------------------------------------

#include <stdint.h>
#include <stdbool.h>

//-----------------------------------------------------------------------------
// RTOS Defines and Kernel Variables
//-----------------------------------------------------------------------------
#define MAX_TASKS 12

// function pointer
typedef void (*_fn)();

// mutex
#define MAX_MUTEXES 1
#define MAX_MUTEX_QUEUE_SIZE 2
#define resource 0
// ADDED: for ipcs()
typedef struct _mutex_info {
    bool lock;
    char ownerName[16];
    uint8_t ownerPriority;
    uint8_t ownerCurrentPriority;
    uint8_t queueSize;
    char queueNames[MAX_MUTEX_QUEUE_SIZE][16];
} mutex_info;

// semaphore
#define MAX_SEMAPHORES 3
#define MAX_SEMAPHORE_QUEUE_SIZE 2
#define keyPressed 0
#define keyReleased 1
#define flashReq 2
// ADDED: for ipcs()
typedef struct _semaphore_info {
    uint8_t count;
    uint8_t queueSize;
    char queueNames[MAX_SEMAPHORE_QUEUE_SIZE][16];
} semaphore_info;

// ADDED: ipcs, ps metadata
typedef struct _ipcs_info {
    mutex_info mutexes[MAX_MUTEXES];
    semaphore_info semaphores[MAX_SEMAPHORES];
} ipcs_info;

typedef struct _thread_info {
    uint32_t pid;
    char name[16];
    uint8_t mutex;
    uint8_t semaphore;
    uint32_t ticks;
    uint16_t cpuPercent;
} thread_info;

typedef struct _ps_info {
    uint8_t threadCount;
    thread_info threads[MAX_TASKS];
} ps_info;

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

bool initMutex(uint8_t mutex);
bool initSemaphore(uint8_t semaphore, uint8_t count);

void initRtos(void);
void startRtos(void);

bool createThread(_fn fn, const char name[], uint8_t priority, uint32_t stackBytes);
void killThread(_fn fn);
void restartThread(_fn fn);
void setThreadPriority(_fn fn, uint8_t priority);

void yield(void);
void sleep(uint32_t tick);
void wait(int8_t semaphore);
void post(int8_t semaphore);
void lock(int8_t mutex);
void unlock(int8_t mutex);

uint32_t* processContextSwitch(uint32_t* currentSp);
void systickIsr(void);
void pendSvIsr(void);
void svCallIsr(void);

// faults.c
uint32_t getCurrentTaskPid(void);
void killCurrentTaskFromFault(void);

#endif
