; Student Name: WON(Brian) HEO, 11/2026

;-----------------------------------------------------------------------------
; faults.s
; Low-level assembly helpers for PSP and CONTROL register
;-----------------------------------------------------------------------------
        .text
        .global setPsp
        .global setAsp
        .global getPsp
        .global getMsp
        .global launchThread
        .global setUnprivilegedMode
        .global setPrivilegedMode
        .global isPrivileged
        .global getIpsr

        .global getPidofSvc
        .global setSchedSvc
        .global setPreemptSvc
        .global setPISvc
        .global getIpcsSvc
        .global getPsSvc
        .global mallocSvc
        .global freeSvc
        .global killThreadSvc
        .global restartThreadSvc
        .global setThreadPrioritySvc
        .global yieldSvc
        .global sleepSvc
        .global waitSvc
        .global postSvc
        .global lockSvc
        .global unlockSvc

; void launchThread(uint32_t stackTop, void (*thread)(void))
; R0 = stackTop, R1= function ptr
launchThread:
        MSR     PSP, R0
        MRS     R2, CONTROL
        ORR     R2, R2, #0x03	; bit[0]: TMPL(go unPriv) bit[1]: SPSEL(psp)
        MSR     CONTROL, R2
        ISB                     ; _fn Thumb_bit(1)
        BX      R1		; (!BX LR with EXC_RETURN) h/w won't pop regs itself

; By AAPCS, the first argument (uint32_t *pStack) is passed in R0
setPsp:
        MSR     PSP, R0
        BX      LR

; Switch thread stack to PSP by setting ASP(1) in CONTROL
setAsp:
        MRS     R0, CONTROL
        ORR     R0, R0, #0x02
        MSR     CONTROL, R0
        ISB
        BX      LR

; read PSP into R0
getPsp:
        MRS     R0, PSP
        BX      LR

; read MSP into R0
getMsp:
        MRS     R0, MSP
        BX      LR

setUnprivilegedMode:
        MRS     R0, CONTROL
        ORR     R0, R0, #0x01   ; set bit to 1 ORR, unPriv
        MSR     CONTROL, R0
        ISB
        BX      LR

setPrivilegedMode:
        MRS     R0, CONTROL
        BIC     R0, R0, #0x01   ; BIC bit clear, PRIV
        MSR     CONTROL, R0
        ISB
        BX      LR

isPrivileged:
        MRS     R0, IPSR
        CBNZ    R0, isPrivTrue      ; Handler mode is always privileged
	MRS     R0, CONTROL         ; In Thread mode, check nPRIV bit
        TST     R0, #0x01           
	ITE     EQ
	MOVEQ   R0, #1              ; bit[0] == 0 -> Privileged
        MOVNE   R0, #0              ; bit[0] == 1 -> Unprivileged
        BX      LR
isPrivTrue:
        MOV     R0, #1
        BX      LR   

; uint32_t getIpsr(void) - returns 0 in Thread mode, exception # in Handler mode
getIpsr:
        MRS     R0, IPSR
        BX      LR

; void waitSvc(int8_t semaphore)
waitSvc:
        SVC     #2
        BX      LR

; void postSvc(int8_t semaphore)
postSvc:
        SVC     #3
        BX      LR

; void lock(int8_t mutex)
lockSvc:
        SVC     #4
        BX      LR

; void unlock(int8_t mutex)
unlockSvc:
        SVC     #5
        BX      LR

; void sleepSvc(void)
sleepSvc:
        SVC     #1
        BX      LR

; void yieldSvc(void)
yieldSvc:
        SVC     #0
        BX      LR

; void setThreadPrioritySvc(_fn fn, uint8_t priority)
setThreadPrioritySvc:
        SVC     #17
        BX      LR

; for shell command with return value        
; bool restartThreadSvc(_fn fn)
restartThreadSvc:
        SVC     #6
        BX      LR

; for shell command with return value        
; bool killThreadSvc(_fn fn)
killThreadSvc:
        SVC     #14
        BX      LR

; void freeSvc(void* address_from_malloc)
freeSvc:
        SVC     #16
        BX      LR

; void* mallocSvc(uint32_t size_in_bytes)
mallocSvc:
        SVC     #15
        BX      LR
        
; void getPsSvc(ps_info* info)
getPsSvc:
        SVC     #13
        BX      LR

; void getIpcsSvc(ipcs_info* info)
getIpcsSvc:
        SVC     #12
        BX      LR

; uint32_t getPidofSvc(const char*)
getPidofSvc:
        SVC     #11
        BX      LR

; void setSchedSvc(bool onOff)
setSchedSvc:
        SVC     #9
        BX      LR

; void setPreemptSvc(bool onOff)
setPreemptSvc:
        SVC     #8
        BX      LR

; void setPISvc(bool onOff)
setPISvc:
        SVC     #7
        BX      LR

        .end
