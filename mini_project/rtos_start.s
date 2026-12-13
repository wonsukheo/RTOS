;-----------------------------------------------------------------------------
; rtos_start.s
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
        .global SVC_Handler

; void launchThread(uint32_t stackTop, void (*thread)(void))
; R0 = stackTop, R1= function ptr
launchThread:
        MSR     PSP, R0
        MRS     R2, CONTROL
        ORR     R2, R2, #0x02
        MSR     CONTROL, R2
        ISB
        BX      R1

; By AAPCS, the first argument (uint32_t *pStack) is passed in R0
setPsp:
        MSR     PSP, R0
        BX      LR

; Switch thread stack to PSP by setting bit 1 (ASP) in CONTROL
setAsp:
        MRS     R0, CONTROL
        ORR     R0, R0, #0x02
        MSR     CONTROL, R0
        ISB
        BX      LR

; Returns the current PSP in R0
getPsp:
        MRS     R0, PSP
        BX      LR

; Returns the current MSP in R0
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

SVC_Handler:
        MRS     R0, CONTROL
        BIC     R0, R0, #0x01   ; BIC bit clear, PRIV
        MSR     CONTROL, R0
        ISB
        BX      LR

isPrivileged:
        MRS     R0, CONTROL 	; Read CONTROL register into R0
        TST     R0, #0x01  		; TEST bit[0], nPRIV
		ITE	EQ	    			; if-then-else block condition on EQ(zero flag)
        MOVEQ	R0, #1	  		; if EQ (bit[0] == 0), set R0 = 1 (Priv)
		MOVNE	R0, #0	   		; if NE (bit[0] == 1), set R0 = 0 (unPriv)
		BX	LR
        
        .end
