// Kernel functions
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
#include "mm.h"
#include "kernel.h"
#include "commandTerminalInterface.h"// my sring functions
#include "faults.h"                   // assembly

// forward declaration, static helper fuction
static void initTimer1(void);
static void initSysTick(void);
static void accumulateCpuTime(void);
static bool killTaskByIndex(uint8_t i);

//-----------------------------------------------------------------------------
// RTOS Defines and Kernel Variables
//-----------------------------------------------------------------------------
#define STATE_INVALID           0    // no task
#define STATE_READY             1    // can start/resume at any time
#define STATE_DELAYED           3    // awaiting timeout
#define STATE_BLOCKED_SEMAPHORE 4    // blocked by semaphore
#define STATE_BLOCKED_MUTEX     5    // blocked by mutex
#define STATE_KILLED            6    // task has been killed (all memory freed)
#define INVALID_INDEX           0XFF // for mutex|semaphore default

// mutex
typedef struct _mutex
{
    bool lock;
    uint8_t queueSize;
    uint8_t processQueue[MAX_MUTEX_QUEUE_SIZE];
    uint8_t lockedBy;
} mutex;
mutex mutexes[MAX_MUTEXES];

// semaphore
typedef struct _semaphore
{
    uint8_t count;
    uint8_t queueSize;
    uint8_t processQueue[MAX_SEMAPHORE_QUEUE_SIZE];
} semaphore;
semaphore semaphores[MAX_SEMAPHORES];

// task states macro moved to .h, so shell.ps() can print

// task
uint8_t taskCurrent = 0;          // index of last dispatched task
uint8_t taskCount = 0;            // total number of valid tasks

// control
bool priorityScheduler = true;    // priority (true) or round-robin (false)
bool priorityInheritance = false; // priority inheritance for mutexes
bool preemption = true;           // preemption (true) or cooperative (false)

// tcb
#define NUM_PRIORITIES   8         // 0 ~ 7
struct _tcb
{
    uint8_t state;                 // see STATE_ values above
    void *pid;                     // used to uniquely identify threads (add of task fn)
    uint32_t stackSize;            // stack size requested with threads created
    void *sp;                      // current stack pointer
    void* stackBase;               // ADDED: used in free(stackBase), init in malloc
    uint8_t priority;              // 0=highest
    uint8_t currentPriority;       // 0=highest (needed for pi)
    uint32_t ticks;                // ticks until sleep complete
    uint64_t srd;                  // MPU subregion disable bits
    char name[16];                 // name of task used in ps command
    uint8_t mutex;                 // index of the mutex in use or blocking the threads
    uint8_t semaphore;             // index of the semaphore that is blocking the threads
    uint32_t cpuTime[2];           // ADDED: ping-pong buffer for cpu %
} tcb[MAX_TASKS];

uint8_t timerBufferIndex = 0;      // save last 1sec cpu usage
uint16_t cpuWindowTicks = 0;       // 1 second window, 1000 systick
uint32_t lastTimer = 0;            // reference time

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

bool initMutex(uint8_t mutex)
{
    bool ok = (mutex < MAX_MUTEXES);
    if (ok) {
        mutexes[mutex].lock = false;
        mutexes[mutex].lockedBy = 0;
        mutexes[mutex].queueSize = 0;
    }
    return ok;
}

bool initSemaphore(uint8_t semaphore, uint8_t count)
{
    bool ok = (semaphore < MAX_SEMAPHORES);
    if (ok) {
        semaphores[semaphore].count = count;
        semaphores[semaphore].queueSize = 0;
    }
    return ok;
}

// REQUIRED: initialize systick for 1ms system timer
void initRtos(void)
{
    uint8_t i;
    taskCount = 0;

    // A. clear out tcb records
    for (i = 0; i < MAX_TASKS; i++)
    {
        tcb[i].state = STATE_INVALID;
        tcb[i].pid = 0;
    }
    // B. Init SysTick & CPU % Timer
    initTimer1();
    initSysTick();
}

// REQUIRED: Implement prioritization to NUM_PRIORITIES
uint8_t rtosScheduler(void)
{
    static uint8_t task = 0xFF;
    // A. PRIO
    if(priorityScheduler) {
        task++;        // 0xFF wraps up to 0 on first call
        if (task >= MAX_TASKS) {
            task = 0;
        }
        
        uint8_t highestPrio = NUM_PRIORITIES;
        uint8_t highestTask = task;
        uint8_t count;

        for (count = 0; count < MAX_TASKS; count++) {
            uint8_t index = (task + count) % MAX_TASKS; // wraps around
            // Look for higher priority ready task
            if (tcb[index].state == STATE_READY) {      
                if (tcb[index].currentPriority < highestPrio) { 
                    highestPrio = tcb[index].currentPriority;
                    highestTask = index;
                    if (highestPrio == 0) {
                        break;  // prio 0 gets turn right away
                    }
                }    
            }
        }
        task = highestTask;
        return task;
    }
    // B. ROUND-ROBIN 
    else { 
        bool ok = false;
        while (!ok) {
            task++;
            if (task >= MAX_TASKS) {
                task = 0;
            }
            ok = (tcb[task].state == STATE_READY);
        }

        return task;
    }   
}

// REQUIRED: modify this function to start the operating system
// by calling scheduler, set srd bits, setting PSP, ASP bit, call fn with fn add in R0
// fn set TMPL bit, and PC <= fn
void startRtos(void)
{
    taskCurrent = rtosScheduler();
    lastTimer = TIMER1_TAV_R;                   // Timer
    applySramAccessMask(tcb[taskCurrent].srd);	// MPU srd apply
    NVIC_ST_CTRL_R |= NVIC_ST_CTRL_ENABLE;      // SysTick EN
    // assembly
    // A. write R0 into PSP (R0: stack top)
    // B. Config CONTROL: TMPL, SPSEL
    // C. ISB -> BX R1 (R1: _fn fn)
    uint32_t stackTop = (uint32_t)tcb[taskCurrent].stackBase + tcb[taskCurrent].stackSize;        
    launchThread(stackTop, (_fn)tcb[taskCurrent].pid);	
}

// REQUIRED:
// add task if room in task list
// A. store the threads name
// B. allocate stack space and store top of stack in sp
// C. pre-load the stack so make it appear that the task has run before (including xPSR)
// D. set the srd bits based on the memory allocation
bool createThread(_fn fn, const char name[], uint8_t priority, uint32_t stackBytes)
{
    bool ok = false;
    uint8_t i = 0;
    bool found = false;

    // A. check boundary
    if (stackBytes == 0 || stackBytes > (8 * 1024) || priority >= NUM_PRIORITIES) {
        return 0;
    }
    if (taskCount < MAX_TASKS)
    {   // B. make sure fn not already in list (prevent reentrancy): overhead O(N)
        while (!found && (i < MAX_TASKS))   
        {
            found = (tcb[i++].pid == fn);
        }
        // C. add threads into tcb[]
        if (!found)
        {   // C-1. find index
            i = 0;
            while (i < MAX_TASKS && tcb[i].state != STATE_INVALID) {i++;}
            if (i == MAX_TASKS) return false;
            
            // C-2. malloc
            if (stackBytes <= 512) {
                stackBytes = 512;                       
            } else { 
                stackBytes = ((stackBytes + 1023) / 1024) * 1024;   // Round-up
            }
            uint32_t* base = (uint32_t*)malloc_from_heap_kernel(stackBytes, i);   
            if (base == 0) {
                return false;
            }                						
            // If 512B fell back into pool1024, update size to match actual allocation
            if ((uint32_t)base >= 0x20002000 && stackBytes < 1024) {
                stackBytes = 1024;
            }
            tcb[i].stackSize = stackBytes;	

            // D. PREPARE 16 WORD REGISTER FOR CONTEXT SWITCH POP
            uint32_t* top = (uint32_t*)((uint8_t*)base + stackBytes);   // cast to Byte addition
            uint32_t* sp = top - 16;              
            sp[15] = 0x01000000;        // xPSR, bit[24] thumb
            sp[14] = (uint32_t)fn;      // PC, return addr
            for (int j = 13; j >= 0; j--) {
                sp[j] = 0;              // h/w push 8 + s/w push 8   ==== h/w pop 8 + s/w pop 8
            }
            tcb[i].sp = sp;
            tcb[i].stackBase = base;
            tcb[i].priority = priority;
            tcb[i].currentPriority = priority;
            tcb[i].mutex = INVALID_INDEX;
            tcb[i].semaphore = INVALID_INDEX;
            tcb[i].cpuTime[0] = 0;
            tcb[i].cpuTime[1] = 0;

            // C-3. update srd but not applied
            uint64_t mask = createNoSramAccessMask();
            addSramAccessWindow(&mask, base, stackBytes);
            tcb[i].srd = mask;

	        myStrncpy(tcb[i].name, name, 16);		
            tcb[i].state = STATE_READY;
            tcb[i].pid = fn;

            taskCount++;				// increment task count
            ok = true;
        }
    } 
    // else return ok(false): no more room
    return ok;
}

// REQUIRED: modify this function to kill a threads
// REQUIRED: free memory, remove any pending semaphore waiting,
//           , mark state as killed
void killThread(_fn fn)
{
    killThreadSvc(fn);
}

// REQUIRED: modify this function to restart a threads, including creating a stack
void restartThread(_fn fn)
{
    restartThreadSvc(fn);
}

// REQUIRED: modify this function to set a threads priority
void setThreadPriority(_fn fn, uint8_t priority)
{
    setThreadPrioritySvc(fn, priority);
}

// REQUIRED: modify this function to yield execution back to scheduler using pendsv
void yield(void)
{
    // unPrivileged tasks calls this function for context switch
    // threads -> Handler Mode enables.. CPU to push 8 regs to caller stack
    yieldSvc();
}

// REQUIRED: modify this function to support 1ms system timer
// execution yielded back to scheduler until time elapses using pendsv
void sleep(uint32_t tick)
{
    // sleep(arg) call -> R[0] <- arg (ARM APCS)
    sleepSvc();
}

// REQUIRED: modify this function to wait a semaphore using pendsv
void wait(int8_t semaphore)
{
    waitSvc(semaphore);
}

// REQUIRED: modify this function to signal a semaphore is available using pendsv
void post(int8_t semaphore)
{
    postSvc(semaphore);
}

// REQUIRED: modify this function to lock a mutex using pendsv
void lock(int8_t mutex)
{
    lockSvc(mutex);
}

// REQUIRED: modify this function to unlock a mutex using pendsv
void unlock(int8_t mutex)
{
    unlockSvc(mutex);
}

// REQUIRED: modify this function to add support for the system timer
// REQUIRED: in preemptive code, add code to request task switch
void systickIsr(void)
{
    int i;
    // Loop tcb[], update ticks, states
    for (i = 0; i < MAX_TASKS; i++) {
        if (tcb[i].state == STATE_DELAYED) {
            tcb[i].ticks--;
            if (tcb[i].ticks == 0) tcb[i].state = STATE_READY;
        }
    }
    // update CPU % every 1 second, 1000 systick isr
    cpuWindowTicks++;
    if (cpuWindowTicks >= 1000) {
        cpuWindowTicks = 0;
        accumulateCpuTime();    // store into tcb[current_task]
        timerBufferIndex ^= 1;  // xor 1
        // start new 1 second window. reset tcb[*].cpuTime
        for (i = 0; i < MAX_TASKS; i++) {
            tcb[i].cpuTime[timerBufferIndex] = 0;
        }
    }
    // If (preemption), force context switch every 1ms | pg160
    if (preemption) NVIC_INT_CTRL_R = NVIC_INT_CTRL_PEND_SV;
}

// REQUIRED: in coop and preemptive, modify this function to add support for task switching
void __attribute__((naked)) pendSvIsr(void)
{
    __asm volatile (
        " MRS R0, PSP               \n"
        " STMDB R0!, {R4-R11}       \n"     // Strobe Multiple, Decrement Before, WriteBack

        " PUSH {R3, LR}             \n"     // 8 bytes -> keeps MSP 8-byte aligned
        " BL processContextSwitch   \n"     // Branch with Link, write on LR
        " POP {R3, LR}              \n"     // pop from MSP
        
        " LDMIA R0!, {R4-R11}       \n"     // Load Multiple, Increment After, writeback
        " MSR PSP, R0               \n"
        " BX LR                     \n"
    );
}

// REQUIRED: modify this function to add support for the service call
// REQUIRED: in preemptive code, add code to handle synchronization primitives
// ATOMIC OPERATION, PROTECTED
void svCallIsr(void)
{
    // psp[0]=R0, psp[1]=R1, psp[2]=R2, psp[3]=R3, psp[4]=R12, psp[5]=LR, psp[6]=PC, psp[7]=xPSR
    uint32_t* psp = getPsp();           
    uint32_t pc = psp[6];
    uint16_t* instruction_ptr = (uint16_t*)(pc - 2);       // pc - (1 thumb instruction == 16bits) = svc instruction (0xDFxx)
    uint8_t svcNumber = (*instruction_ptr) & 0xFF;
    uint8_t i = 0;

    switch (svcNumber)
    {
        case 0:  // yield: context switch, set PendSV
            NVIC_INT_CTRL_R = 0x10000000;   
            break;
        case 1:  // sleep: update ticks with R0 arg, change state, set PendSV
            if (psp[0] > 0) {   // Prevent Underflow
                tcb[taskCurrent].ticks = psp[0];
                tcb[taskCurrent].state = STATE_DELAYED;
            }
            NVIC_INT_CTRL_R = 0x10000000;
            break;
        case 2:  // wait(sem)
        {
            uint8_t sIndex = psp[0];
            semaphore* s = &semaphores[sIndex];

            if (s->count > 0) {  // Available: return
                tcb[taskCurrent].semaphore = sIndex;
                s->count = s->count - 1;
            } else {		     // Unavailable: get in queue
                if (s->queueSize < MAX_SEMAPHORE_QUEUE_SIZE) {
                    s->processQueue[s->queueSize++] = taskCurrent;
                    tcb[taskCurrent].state = STATE_BLOCKED_SEMAPHORE;
                    tcb[taskCurrent].semaphore = sIndex;
                    NVIC_INT_CTRL_R = 0x10000000;
                } else {
                    while(1); // unexepcted bug
                }
            }
            break;
        }
        case 3:  // post(sem)
        {
            uint8_t sIndex = psp[0];
            semaphore* s = &semaphores[sIndex];
            
            if (s->queueSize > 0) {     // s->count == 0 
                uint8_t newtaskIndex = s->processQueue[0];
                tcb[newtaskIndex].state = STATE_READY;
                
                for (int i = 0; i < s->queueSize - 1; i++){
                    s->processQueue[i] = s->processQueue[i + 1];
                }
                s->queueSize--;
            } else {                    // uint8_t count
                if(s->count < 255) s->count++;
            }
            break;
        }
        case 4:  // lock(mutex)
        { 
            uint8_t mutexIndex = psp[0];// lock(arg)-> R0 -> psp[0]
            mutex* m = &mutexes[mutexIndex];

            if (m->lock == 0) {		    // A. Available
                tcb[taskCurrent].mutex = mutexIndex;
                m->lock = 1;
                m->lockedBy = taskCurrent; 	 
            } else {			 	    // B. Locked by other threads
                if (m->queueSize < MAX_MUTEX_QUEUE_SIZE) {
                    m->processQueue[m->queueSize++] = taskCurrent;
                    tcb[taskCurrent].state = STATE_BLOCKED_MUTEX;
		            tcb[taskCurrent].mutex = mutexIndex;
                    
                    // Prevent Priority Inversion
                    uint8_t mutexLockedby = m->lockedBy;
                    if (priorityInheritance && tcb[taskCurrent].currentPriority < tcb[mutexLockedby].currentPriority) {
                        tcb[mutexLockedby].currentPriority = tcb[taskCurrent].currentPriority;
                    }
                    // pendSV
                    NVIC_INT_CTRL_R = 0x10000000;
                } else {
                    // unexpected bug. out of resource
                    while (1);
                }
            }
            break;
        }
        case 5:  // unlock(mutex)
        {    
            uint8_t mutexIndex = psp[0];            
            mutex* m = &mutexes[mutexIndex];

            // Verify Locked by currnetTask
            if (m->lock && m->lockedBy == taskCurrent) {
                // Priority Inversion
                tcb[taskCurrent].currentPriority = tcb[taskCurrent].priority;
                tcb[taskCurrent].mutex = INVALID_INDEX;

                if (m->queueSize > 0) {
                    // next in queue get mutex
                    uint8_t newtaskIndex = m->processQueue[0];
                    m->lockedBy = newtaskIndex;
                    tcb[newtaskIndex].state = STATE_READY;
                    
                    for (int i = 1; i < m->queueSize; i++) {
                        if (priorityInheritance) {
                            if (tcb[m->processQueue[i]].currentPriority < tcb[newtaskIndex].currentPriority)
                                tcb[newtaskIndex].currentPriority = tcb[m->processQueue[i]].currentPriority;
                        }   
                        m->processQueue[i - 1] = m->processQueue[i];
                    }
                    m->queueSize--;
                    // pendSV if new task's priority is higher than unlock task
                    if (priorityScheduler && tcb[newtaskIndex].currentPriority < tcb[taskCurrent].currentPriority) {
                        NVIC_INT_CTRL_R = 0x10000000;
                    } 
                } else {
                    m->lock = 0;	// EMPTY QUEUE
                }		
            }
            break;
        }
        case 6:  // restartthreads(_fn fn)
        {
            _fn fn = (_fn)psp[0];
            bool bRestarted = 0;

            for (int i = 0; i < MAX_TASKS; i++) {
                if (tcb[i].pid == fn && tcb[i].state == STATE_KILLED) {
                    uint32_t* base = (uint32_t*)malloc_from_heap_kernel(tcb[i].stackSize, i);
                    
                    if (base == 0) {
                        break;      // malloc fail
                    }
                    // same logic from createThread
                    // C. PREPARE 16 WORD REGISTER FOR CONTEXT SWITCH POP
                    uint32_t* top = (uint32_t*)((uint8_t*)base + tcb[i].stackSize);   // cast to Byte addition
                    uint32_t* sp = top - 16;              
                    sp[15] = 0x01000000;        // xPSR, bit[24] thumb
                    sp[14] = (uint32_t)fn;      // PC, return addr
                    for (int j = 13; j >= 0; j--) {
                        sp[j] = 0;              // h/w push 8 + s/w push 8   ==== h/w pop 8 + s/w pop 8
                    }
                    tcb[i].sp = sp;
                    tcb[i].stackBase = base;
                    tcb[i].currentPriority = tcb[i].priority;
                    tcb[i].ticks = 0;
                    tcb[i].mutex = INVALID_INDEX;
                    tcb[i].semaphore = INVALID_INDEX;
                    tcb[i].cpuTime[0] = 0;
                    tcb[i].cpuTime[1] = 0;
                    
                    // D. store srd but not applied
                    uint64_t mask = createNoSramAccessMask();
                    addSramAccessWindow(&mask, base, tcb[i].stackSize);
                    tcb[i].srd = mask;
                    
                    tcb[i].state = STATE_READY;
                    taskCount++;
                    bRestarted = 1;
                    break;
                }
            }
            psp[0] = bRestarted ? 1 : 0;    // write 0 if fail
            break;
        }
        case 7:  // pi(1|0);
        {
            priorityInheritance = psp[0];
            break;
        }
        case 8:  // preempt(1|0);
        {
            preemption = psp[0];
            break;
        }
        case 9:  // sched(1|0);
        {
            priorityScheduler = psp[0];
            break;
        }
        case 10: // reboot(), pg 164
        {
            // wait for putsUart0();
            while (UART0_FR_R & UART_FR_BUSY);
            // Application Interrupt and Reset Control (p164)
            // 0x05FA0004
            NVIC_APINT_R = NVIC_APINT_VECTKEY | NVIC_APINT_SYSRESETREQ; 
            // Mem Barrier instruction
            // dsb (data sync barrier): pause CPU until memory write on h/w
            __asm(" dsb\n");
            // wait for reset to kick in
            while (1);

            break;
        }
        case 11: // pidof(proc_name)
        {
            const char* proc_name = (const char*)psp[0];

            for (i = 0; i < MAX_TASKS; i++) {
                if (tcb[i].state != STATE_INVALID
                    && myStrCmp(tcb[i].name, proc_name)) {
                    psp[0] = (uint32_t)tcb[i].pid;
                    break;
                }
            } 
            if (i == MAX_TASKS) psp[0] = (uint32_t)0xFFFFFFFF;
            break;
        }
        case 12: // ipcs(icps_info* out)
        {
            ipcs_info* out = (ipcs_info*)psp[0];
            // mutex metadata(?)
            for (i = 0; i < MAX_MUTEXES; i++) {
                out->mutexes[i].lock = mutexes[i].lock;
                out->mutexes[i].queueSize = mutexes[i].queueSize;

                if (mutexes[i].lock) {
                    uint8_t owner = mutexes[i].lockedBy;    // index
                    myStrncpy(out->mutexes[i].ownerName, tcb[owner].name, 16);
                    out->mutexes[i].ownerPriority = tcb[owner].priority;
                    out->mutexes[i].ownerCurrentPriority = tcb[owner].currentPriority;
                } else {
                    out->mutexes[i].ownerName[0] = '\0';
                    out->mutexes[i].ownerPriority = 0;
                    out->mutexes[i].ownerCurrentPriority = 0;
                }
                for (int j = 0; j < mutexes[i].queueSize && j < MAX_MUTEX_QUEUE_SIZE; j++) {
                    uint8_t blocked = mutexes[i].processQueue[j];
                    myStrncpy(out->mutexes[i].queueNames[j], tcb[blocked].name, 16);
                }
            }
            // semaphore metadata(?)
            for (i = 0; i < MAX_SEMAPHORES; i++) {
                out->semaphores[i].count = semaphores[i].count;
                out->semaphores[i].queueSize = semaphores[i].queueSize;

                for (int j = 0; j < semaphores[i].queueSize && j < MAX_SEMAPHORE_QUEUE_SIZE; j++) {
                    uint8_t blocked = semaphores[i].processQueue[j];
                    myStrncpy(out->semaphores[i].queueNames[j], tcb[blocked].name, 16);
                }
            }
            break;
        }
        case 13: // ps(ps_info* out)
        {
            ps_info* out = (ps_info*)psp[0];
            // cpu %time denominator calculation
            uint8_t cpuTimeBufferIndex = timerBufferIndex ^ 1;   // index 0,1: 2 buffer take turn
            uint64_t totalTime = 0;
            for (i = 0; i < MAX_TASKS; i++) {
                if (tcb[i].state != STATE_INVALID) {
                    totalTime += tcb[i].cpuTime[cpuTimeBufferIndex];
                }
            }

            uint8_t idx = 0;
            for (i = 0; i < MAX_TASKS; i++) {
                if (tcb[i].state != STATE_INVALID) {
                    out->threads[idx].pid = (uint32_t)tcb[i].pid;
                    myStrncpy(out->threads[idx].name, tcb[i].name, 16);
                    
                    out->threads[idx].mutex = (tcb[i].state == STATE_BLOCKED_MUTEX) ?
                        tcb[i].mutex : INVALID_INDEX;
                    out->threads[idx].semaphore = (tcb[i].state == STATE_BLOCKED_SEMAPHORE) ?
                        tcb[i].semaphore : INVALID_INDEX;
                    out->threads[idx].ticks = (tcb[i].state == STATE_DELAYED) ?
                        tcb[i].ticks : 0;

                    // 40 Mhz clock tick = 25 ns -> TIMER1 32bit max ~ 107 sec
                    // fixed point to avoid using float (extra register push)
                    // 100.00 -> 10000.0 fits in 2^16
                    if (totalTime > 0) {
                        out->threads[idx].cpuPercent = (uint16_t)
                        (((uint64_t)tcb[i].cpuTime[cpuTimeBufferIndex] * 10000) / totalTime);
                    } else {
                        out->threads[idx].cpuPercent = 0;
                    }
                    idx++;
                }
            }
            out->threadCount = idx;
            break;
        }
        case 14: // killTaskByindex(i) <- SVC #14 <- killThreadSvc(fault.s) <- shell.c
        {
            _fn fn = (_fn)psp[0];
            bool bKilled = 0;

            for (int i = 0; i < MAX_TASKS; i++) {
                if (tcb[i].pid == fn ) {                    
                    bKilled = killTaskByIndex(i);
                    break;
                }
            } 
            psp[0] = bKilled ? 1 : 0;   // write 0 if fail
            break;
        }
        case 15: // mallocSvc()(fault.s) <- malloc_from_heap(mm.c) <- lenghtyfn()(task.c)
        {
            uint32_t size_in_bytes = psp[0];
            void* base = malloc_from_heap_kernel(size_in_bytes, taskCurrent);

            if (base != 0) {
                uint32_t allocSize = ((uint32_t)base < 0x20002000) ? 
                    512 : ((size_in_bytes + 1023) / 1024) * 1024;
                    addSramAccessWindow(&tcb[taskCurrent].srd, (uint32_t*)base, allocSize);
                    applySramAccessMask(tcb[taskCurrent].srd);
            }

            psp[0] = (uint32_t)base;
            break;
        }
        case 16: // freeSvc(void *ptr) <- free_to_heap(): for designated free
        {
            void* ptr = (void*)psp[0];
            // expect to be called by currentTask
            if (ptr != tcb[taskCurrent].stackBase) {
                uint32_t freedSize = free_block_kernel(ptr, taskCurrent);
                if (freedSize > 0) {
                    removeSramAccessWindow(&tcb[taskCurrent].srd, (uint32_t*)ptr, freedSize);
                    applySramAccessMask(tcb[taskCurrent].srd);
                }
            }
            break;
        }
	    case 17: // setThreadPrio(_fn fn, uint8_t priority)
	    {        // fn -> R0/psp[0], priority -> R1/psp[1]
            if (psp[1] >= NUM_PRIORITIES) {
                break;  // invalid priority
            }

            for (int i = 0; i < MAX_TASKS; i++) {
                if ((uint32_t)tcb[i].pid == (uint32_t)psp[0]) {
                    if (tcb[i].state != STATE_INVALID) {
                        uint8_t savedPriority = tcb[i].priority;
                        tcb[i].priority = psp[1];
                        // if currentPriority is lower than newPriority
                        // or if Priority was lower than currentPriority
                        // Not currently boosted
                        // Currently boosted, and new priority is even higher
                        // Currently boosted, and new priority is lower than the boost
                        if (tcb[i].currentPriority == savedPriority || tcb[i].currentPriority > psp[1]) {
                            tcb[i].currentPriority = psp[1];
                        }
                        break;
                    } else {
                        break;
                    }
                }
            }

            break;
	    }
        default:
            break;
    }

}

uint32_t* processContextSwitch(uint32_t* currentSp)
{
    // pendSV can be preemptted by higher prio systickISR
    // guard against, for correct cpuTime buffer index
    __asm(" CPSID I");  // Change Processor State, Intr Disable
    accumulateCpuTime(); // tempo block all interrupts (systick, uart)

    //currentSp holds psp after hw push 8 register
    if (tcb[taskCurrent].state != STATE_KILLED) {
        tcb[taskCurrent].sp = currentSp;
    }

    taskCurrent = rtosScheduler();
    applySramAccessMask(tcb[taskCurrent].srd);

    __asm(" CPSIE I");  // Interrupt Enable
    return (uint32_t*)tcb[taskCurrent].sp;
}

// Accumulate elapsed hardware timer ticks for the currently running task
static void accumulateCpuTime(void)
{
    uint32_t now = TIMER1_TAV_R;          // TIMER_A_VALUE
    uint32_t delta = now - lastTimer;     // 32 bits wrap-around substration
                                          // A + (2'comp B) = A - B + 2^n
    lastTimer = now; 
    if (tcb[taskCurrent].state != STATE_INVALID) {
        tcb[taskCurrent].cpuTime[timerBufferIndex] += delta;
    }
}

// called by fault.c
uint32_t getCurrentTaskPid(void)
{
    return (uint32_t)tcb[taskCurrent].pid;
}

void killCurrentTaskFromFault(void)
{
    killTaskByIndex(taskCurrent);
}

// do not kill idle!!
static bool killTaskByIndex(uint8_t i)
{
    if (i >= MAX_TASKS || tcb[i].state == STATE_INVALID || tcb[i].state == STATE_KILLED) {
        return false;
    }
    // A-1. Semaphore update
    uint8_t sIndex = tcb[i].semaphore;
    if (tcb[i].state == STATE_BLOCKED_SEMAPHORE) {
        semaphore* s = &semaphores[sIndex];
        for (int j = 0; j < s->queueSize; j++) {
            if (s->processQueue[j] == i) {          // SHIFT <<
                for (int k = j; k < s->queueSize - 1; k++) {
                    s->processQueue[k] = s->processQueue[k + 1];
                }
                s->queueSize--;
                break;
            }
        }
        tcb[i].semaphore = INVALID_INDEX;
    }
    // A-2. Mutex update (do not unlock)
    uint8_t mIndex = tcb[i].mutex;
    if (tcb[i].state == STATE_BLOCKED_MUTEX) {
        mutex* m = &mutexes[mIndex];
        for (int j = 0; j < m->queueSize; j++) {
            if (m->processQueue[j] == i) { // SHIFT <<
                for (int k = j; k < m->queueSize - 1; k++) {
                    m->processQueue[k] = m->processQueue[k + 1];
                }
                m->queueSize--;
                break;
            }
        }
        tcb[i].mutex = INVALID_INDEX;
    }

    // B. Mark state as killed (pid & stackSize unchanged for restart)
    tcb[i].state = STATE_KILLED;
    tcb[i].sp = 0;
    tcb[i].currentPriority = tcb[i].priority;
    tcb[i].ticks = 0;
    tcb[i].srd = createNoSramAccessMask();

    // C. free all heap blocks owned by this thread
    free_thread_to_heap(i);
    tcb[i].stackBase = 0;
    taskCount -= 1;
    
    // D. Trigger pendSV if killing currently running task
    if (i == taskCurrent) {
        NVIC_INT_CTRL_R = 0x10000000;
    }
    return true;
}

static void initSysTick(void)
{
    // 1. Config SysTick 
    NVIC_ST_CTRL_R = 0;
    NVIC_ST_RELOAD_R = 40000 - 1;   // 40 Mhz period * 40000 = 1 ms
    NVIC_ST_CURRENT_R = 0;
    // 2. Set Priority (p172)
    // SYS_PRI3: [31:29]SysTick(2), [23:21]PendSV(7)
    // 0010 0000 1110 0 0 0 0 0
    NVIC_SYS_PRI3_R = (NVIC_SYS_PRI3_R & 0x0000FFFF) | 0x40E00000;
    // 3. Config CTRL, ENABLE at startRtos()
    NVIC_ST_CTRL_R = NVIC_ST_CTRL_CLK_SRC | NVIC_ST_CTRL_INTEN;
}

// Configure 32-bit periodic TIMER1 for CPU% tracking
static void initTimer1(void)
{
    // 1. ENABLE CLOCK ON TIMER1 (p338)
    SYSCTL_RCGCTIMER_R |= SYSCTL_RCGCTIMER_R1;
    _delay_cycles(3);

    // 2. TIMER1 CONFIG (p737)
    TIMER1_CTL_R &= ~TIMER_CTL_TAEN;        // p737
    TIMER1_CFG_R =  TIMER_CFG_32_BIT_TIMER; // p727, 0x0
    // TIMER_A_MODE REGISTER (p730, 0x2 periodic, 0x1 count up)
    TIMER1_TAMR_R = TIMER_TAMR_TAMR_PERIOD | TIMER_TAMR_TACDIR;
    TIMER1_TAILR_R = 0xFFFFFFFF;            // p756, TAM Interval Load
    TIMER1_TAV_R = 0;                       // p766, TA Value
    TIMER1_CTL_R |= TIMER_CTL_TAEN;
}
