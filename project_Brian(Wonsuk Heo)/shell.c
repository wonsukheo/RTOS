// Shell functions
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
#include "shell.h"
#include "kernel.h"          // rtos functions
// REQUIRED: Add header files here for your strings functions, ...
#include "uart0.h"           // myUartprintf()

//-----------------------------------------------------------------------------
// RTOS Defines and Kernel Variables
//-----------------------------------------------------------------------------

// for ps() and ipcs(), based on kernel.h
static const char* const mutexNames[MAX_MUTEXES] = { "resource" };
static const char* const semNames[MAX_SEMAPHORES] = { "keyPressed", "keyReleased", "flashReq" };

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

// REQUIRED: add processing for the shell commands through the UART here
void shell(void)
{
    putsUart0("\r\nRTOS Shell ready. Type 'help' for commands.\r\n");
    while (true) {
        USER_DATA data = {0};
        
        putsUart0("\r\n> ");    // input prompt
        getsUart0(data.buffer);
        delimeterParseFields(&data);

        if (isCommand(&data, "reboot", 0)) {
            putsUart0("Restart processor.\r\n");
            __asm(" SVC #10");
        } 
        else if (isCommand(&data, "ps", 0)) {
            ps();
        }
        else if (isCommand(&data, "ipcs", 0)) {
            ipcs();
        }
        else if (isCommand(&data, "kill", 1)) {
            kill(getFieldInteger(&data, 1));
        }
        else if (isCommand(&data, "pkill", 1)) {
            pkill(getFieldString(&data, 1));
        }
        else if (isCommand(&data, "pi", 1)) {
            // myStrCmp return 1 if same
            bool b = (myStrCmp(getFieldString(&data, 1), "on"));
            pi(b);
        }
        else if (isCommand(&data, "preempt", 1)) {
            bool b = (myStrCmp(getFieldString(&data, 1), "on"));
            preempt(b);
        }
        else if (isCommand(&data, "sched", 1)) {
            bool b = (myStrCmp(getFieldString(&data, 1), "prio"));
            sched(b);
        } 
        else if (isCommand(&data, "pidof", 1)) {
            char proc_name[16];
            myStrncpy(proc_name, (getFieldString(&data, 1)), 16);
	        pidof(proc_name);
        } 
        else if (isBackground(&data)) {
            const char* proc_name = getFieldString(&data, 0);
            uint32_t pid = getPidofSvc(proc_name);

            if (pid != 0xFFFFFFFF) {
                if (restartThreadSvc((_fn)pid)) {
                    myUartprintf("%s restarted\r\n", proc_name);
                } else {
                    myUartprintf("%s failed to start (already running or out of heap)\r\n", proc_name);
                }
            } else {
                putsUart0("Unknown Program\r\n");
            }
        }
        else if (isCommand(&data, "help", 0)) {
            help();
        }
        else {
            putsUart0("Undefined Command\r\n");
        }
    }
}

void help(void)
{
    putsUart0("\r\nAvailable Commands:\r\n");
    putsUart0("  ps                  - Display thread status and CPU usage\r\n");
    putsUart0("  ipcs                - Display mutex and semaphore status\r\n");
    putsUart0("  pidof <name>        - Display PID of a thread\r\n");
    putsUart0("  kill <pid>          - Kill thread by PID (hex 0x... or dec)\r\n");
    putsUart0("  pkill <name>        - Kill thread by name\r\n");
    putsUart0("  <name> &            - Restart killed thread in background\r\n");
    putsUart0("  pi <on|off>         - Toggle priority inheritance\r\n");
    putsUart0("  preempt <on|off>    - Toggle preemption\r\n");
    putsUart0("  sched <prio|rr>     - Select priority or round-robin scheduler\r\n");
    putsUart0("  reboot              - Restart processor\r\n");
    putsUart0("  help                - Show this command list\r\n");
}

// expect "proc_name &"
bool isBackground(USER_DATA* data)
{
    return (data->fieldCount == 2) && myStrCmp(getFieldString(data, 1), "&");
}

// Display process(thread) status
void ps(void)
{
    ps_info info = {0};
    getPsSvc(&info);    //SvcIsr #13

    putsUart0("\r\nPID        | NAME            | CPU%   | INFO\r\n");
    putsUart0("-----------------------------------------------------\r\n");

    for (uint8_t i = 0; i < info.threadCount; i++) {
        thread_info* t = &(info.threads[i]);

        uint16_t whole = t->cpuPercent / 100 ;      // 12.00% -> 12
        uint16_t fraction =  t->cpuPercent % 100;   // xx.15% -> 15
        myUartprintf("%x | %s | %u.%s%u%% | "
            , t->pid, t->name, whole, (fraction < 10) ? "0" : "", fraction);

        if (t->ticks > 0) {                         // 1 systick = 1 ms
            myUartprintf("sleep: %u ms", t->ticks);
        } else if (t->mutex < MAX_MUTEXES) {
            myUartprintf("blocked by mutex: %s", mutexNames[t->mutex]);
        } else if (t->semaphore < MAX_SEMAPHORES) {
            myUartprintf("blocked by sem: %s", semNames[t->semaphore]);
        } else {
            putsUart0("-");
        }
        putsUart0("\r\n");
    }
}

// Display inter-process communication status
void ipcs(void)
{
    ipcs_info info = {0};

    getIpcsSvc(&info);  // SvcIsr #12

    putsUart0("\r\n--- MUTEXES ---\r\n");
    for (int i = 0; i < MAX_MUTEXES; i++) {
        mutex_info* m = &info.mutexes[i];
    
        putsUart0(mutexNames[i]);
        if (m->lock) {  // i miss using printf, so i wrote mine
            myUartprintf(" | Locked by %s (prio %u -> %u)"
                , m->ownerName, m->ownerPriority, m->ownerCurrentPriority);
        } else {
            putsUart0(" | Unlocked");
        }

        myUartprintf(" | Queue (%u): ", m->queueSize);
        if (m->queueSize == 0) {
            putsUart0("none");
        } else {
            for (int j = 0; j < m->queueSize; j++) {
                if (j > 0) putsUart0(",");
                putsUart0(m->queueNames[j]);
            }
        }
        putsUart0("\r\n");
    }

    putsUart0("\r\n--- SEMAPHORES ---\r\n");
    for (int i = 0; i < MAX_SEMAPHORES; i++) {
        semaphore_info* s = &(info.semaphores[i]);

        myUartprintf("%s | Count: %u | Queue (%u): "
            , semNames[i], s->count, s->queueSize);
        if (s->queueSize == 0) {
            putsUart0("none");
        } else {
            for (int j = 0; j < s->queueSize; j++) {
                if (j > 0) putsUart0(",");
                putsUart0(s->queueNames[j]);
            }
        }
        putsUart0("\r\n");
    }
}

// Kill process with matching PID 
void kill(uint32_t pid)
{
    // SVC #14
    if (killThreadSvc((_fn)pid)) {
        myUartprintf("%x killed\r\n", pid);
    } else {
        myUartprintf("%x not killed\r\n", pid);
    }
}

// Kill process with matching name
void pkill(const char* pname)
{
    // SVC #11
    uint32_t pid = getPidofSvc(pname);
    // SVC #14
    if (killThreadSvc((_fn)pid)) {
        myUartprintf("%s killed\r\n", pname);
    } else {
        myUartprintf("%s not killed\r\n", pname);
    }
}

// Display PID of process
void pidof(const char* pname)
{
    uint32_t pid = getPidofSvc(pname);
    printHex32bit(pid);
}

// Turn priorityInheritance ON/OFF
void pi(bool onOff)
{
    setPISvc(onOff);
    if (onOff) putsUart0("pi on\r\n");
    else putsUart0("pi off\r\n");
}

// Turn preemption ON/OFF
void preempt(bool onOff)
{
    setPreemptSvc(onOff);
    if (onOff) putsUart0("preempt on\r\n");
    else putsUart0("preempt off\r\n");
}

// Turn priorityScheduler ON/OFF
void sched(bool prioRR)
{
    setSchedSvc(prioRR);
    if (prioRR) putsUart0("sched prio\r\n");
    else putsUart0("sched rr\r\n");
}
