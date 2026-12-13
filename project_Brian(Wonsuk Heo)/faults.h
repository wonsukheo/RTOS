// Faults functions
// J Losh

// Student Name: WON(Brian) HEO, 11/2026

//-----------------------------------------------------------------------------
// Hardware Target
//-----------------------------------------------------------------------------

// Target uC:       TM4C123GH6PM
// System Clock:    40 MHz

#ifndef FAULTS_H_
#define FAULTS_H_

#include <stdint.h>
#include <stdbool.h>
#include "kernel.h"

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------
void initFaultHandlers(void);
void mpuFaultIsr(void);
void hardFaultIsr(void);
void busFaultIsr(void);
void usageFaultIsr(void);

//-----------------------------------------------------------------------------
// Assembly Subroutines (defined in faults.s)
//-----------------------------------------------------------------------------
void* mallocSvc(uint32_t size_in_bytes);
void freeSvc(void* address_from_malloc);

bool restartThreadSvc(_fn fn);
bool killThreadSvc(_fn fn);
void getPsSvc(ps_info* info);
void getIpcsSvc(ipcs_info* info);
uint32_t getPidofSvc(const char*);
void setSchedSvc(bool onOff);
void setPreemptSvc(bool onOff);
void setPISvc(bool onOff);
void launchThread(uint32_t stackTop, void (*thread)(void));
void setPsp(uint32_t *pStack);
void setAsp(void);
uint32_t *getPsp(void);
uint32_t *getMsp(void);
void setUnprivilegedMode(void);
void setPrivilegedMode(void);
bool isPrivileged(void);
uint32_t getIpsr(void);
void waitSvc(int8_t semaphore);
void postSvc(int8_t semaphore);
void lockSvc(int8_t mutex);
void unlockSvc(int8_t mutex);
void sleepSvc(void);
void yieldSvc(void);
void setThreadPrioritySvc(_fn fn, uint8_t priority);

#endif
