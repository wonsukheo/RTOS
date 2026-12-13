#ifndef RTOS_START_H_
#define RTOS_START_H_

void setPsp(uint32_t stack_top);

void setAsp(void);

void launchThread(uint32_t stackTop, void (*thread)(void));

uint32_t* getPsp(void);

uint32_t* getMsp(void);

void setUnprivilegedMode(void);

void setPrivilegedMode(void);

void SVC_Handler(void);

bool isPrivileged(void);

#endif
