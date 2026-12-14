# RTOS, 26Fall UTA, instructor: Dr. Losh

# Bare-Metal ARM Cortex-M4 RTOS (TM4C123GXL)

![Language](https://img.shields.io/badge/Language-C99%20%26%20ARM%20Thumb--2%20ASM-blue)
![Target](https://img.shields.io/badge/Target-TM4C123GH6PM%20(Cortex--M4)-red)
![IDE](https://img.shields.io/badge/Toolchain-TI%20Code%20Composer%20Studio-green)
![Dependencies](https://img.shields.io/badge/Stdlib-Zero--Dependency%20Bare--Metal-orange)

A preemptive, priority-based Real-Time Operating System built from scratch in **C99** and **ARM Thumb-2 Assembly** for the TI **EK-TM4C123GXL** (40 MHz Cortex-M4), featuring **runtime-configurable scheduling** (Preemptive/Cooperative & Priority/Round-Robin). Designed without standard library dependencies, the kernel implements hardware **Memory Protection Unit (MPU)** isolation, a custom pool-based dynamic heap allocator, priority inheritance, fault containment with live OS recovery, and an interactive UART command-line shell.

---

## Demo Video

<!-- Replace the image and link below once your demo video is uploaded (YouTube or GitHub drag-and-drop MP4/GIF) -->
[![RTOS Hardware Demo](https://img.youtube.com/vi/YOUR_VIDEO_ID/0.jpg)](https://youtu.be/YOUR_VIDEO_ID)

> *Watch the full hardware walkthrough on the EK-TM4C123GXL (5 LEDs, 7 pushbuttons, and live UART shell):*
> - `0:00` – Boot sequence, 10 concurrent threads, and real-time `ps` CPU profiling
> - `0:20` – Runtime scheduler switching (`preempt on/off`) with uncooperative thread test
> - `0:50` – Semaphore signaling (`OneShot`), `pkill`, and background restart (`<name> &`)
> - `1:15` – Live MPU Fault containment (`Errant`), register dump, and zero-downtime recovery
> - `1:45` – Mutex Priority Inheritance (`pi off/on`, `ipcs`) & dynamic priority promotion (`PB4`)

---

## Project Overview

| Category | Implementation Details |
| :--- | :--- |
| **Target Hardware** | TI EK-TM4C123GXL (TM4C123GH6PM @ 40 MHz, 256 KiB Flash, 32 KiB SRAM), 5 LEDs, 7 Pushbuttons, UART0 (115200 8N1) |
| **Scheduler** | 8 priority levels (`0` highest – `7` lowest), runtime toggle between **Priority** & **Round-Robin**, **Preemptive** (1 ms SysTick) & **Cooperative** |
| **Memory & Security** | 7-region ARM MPU with 40-bit Subregion Disable (SRD) per-thread masks, Execute-Never (`XN`) on SRAM/Peripherals, custom 512 B / 1 KiB pool allocator |
| **IPC & Sync** | Mutexes with toggleable **Priority Inheritance**, Counting Semaphores, hardware-timed `sleep()`, cooperative `yield()` |
| **Fault Containment** | Dedicated MemManage (MPU), BusFault, UsageFault (`DIV0` + `UNALIGNED`), and HardFault handlers; kills offending thread and resumes RTOS |
| **Diagnostics & CLI** | Zero-dependency `myUartprintf`, hardware `TIMER1` fixed-point CPU% profiler, POSIX-style shell (`ps`, `ipcs`, `kill`, `pkill`, `pidof`, `&`, `reboot`) |

### SRAM & MPU Memory Map (32 KiB Total)

```text
0x2000_0000 ┌──────────────────────────────────────────────────────────┐
            │ Region 0 (4 KiB: 8 x 512 B)  — Kernel Only (MSP + .bss)  │  Privileged RW / Unpriv Blocked (XN)
0x2000_1000 ├──────────────────────────────────────────────────────────┤
            │ Region 1 (4 KiB: 8 x 512 B)  — User Pool (512 B blocks)  │  Dynamic Per-Thread SRD Mask (XN)
0x2000_2000 ├──────────────────────────────────────────────────────────┤
            │ Region 2 (8 KiB: 8 x 1 KiB)  — User Pool (1 KiB blocks)  │  Dynamic Per-Thread SRD Mask (XN)
0x2000_4000 ├──────────────────────────────────────────────────────────┤
            │ Region 3 (8 KiB: 8 x 1 KiB)  — User Pool (1 KiB blocks)  │  Dynamic Per-Thread SRD Mask (XN)
0x2000_6000 ├──────────────────────────────────────────────────────────┤
            │ Region 4 (8 KiB: 8 x 1 KiB)  — User Pool (1 KiB blocks)  │  Dynamic Per-Thread SRD Mask (XN)
0x2000_8000 └──────────────────────────────────────────────────────────┘
            • Region 5: Flash (0x0000_0000, 256 KiB) — Full Access (RWX)
            • Region 6: Peripherals (0x4000_0000, 512 MB) — Full Access (RW, XN)
```
---

## What I Learned

* **End-to-End Bare-Metal Boot & Memory Layout:** Traced system bring-up from reset through 40 MHz clock/peripheral init, custom linker section placement (`.cmd`), MPU configuration, and initial thread stack creation—seeing how multi-file C99 + Assembly modules link into Flash and isolated SRAM regions.
* **Privilege Separation & Hardware MPU Isolation:** Enforced true user/kernel separation on Cortex-M4 (`PSP` in Unprivileged Thread Mode vs. `MSP` in Privileged Handler Mode) with dynamic 40-bit SRD masks and a custom 512 B / 1 KiB pool allocator that prevents cross-thread corruption and reclaims heap blocks on thread exit or fault.
* **Context Switching, Exceptions & ARM Thumb-2 Assembly:** Implemented the hardware/software register stacking split in a naked `PendSV` ISR (`R4–R11` + `EXC_RETURN`), synthetic 16-word initial stack frames, `SVC` opcode decoding (`PC - 2`), AAPCS-compliant `.s` assembly wrappers, and `DMB`/`DSB`/`ISB` memory barriers.
* **Real-Time Scheduling & IPC Synchronization:** Built runtime-switchable Priority/Round-Robin and Preemptive/Cooperative scheduling alongside counting semaphores, timed `sleep()`, and mutex **Priority Inheritance** to prevent priority inversion.
* **Low-Overhead Profiling & Fault Containment:** Learned where to charge per-thread `TIMER1` ticks (both `SysTick` and `PendSV` context switches) using ping-pong double buffers and integer fixed-point math (`0.01%` precision, no FPU overhead), and engineered fault ISRs that dump diagnostics, kill only the offending thread, and keep the OS running.

---

## Debugging & Troubleshooting Highlights

*Click any item below to expand the root cause and fix:*

<details>
<summary><b>1. MPU Fault on Unprivileged Shell Accessing UART Software Buffer</b></summary>

- **Symptom:** Once MPU isolation blocked `.bss` (Region 0) from unprivileged threads, calling `getsUart0()` from the unprivileged `Shell` thread immediately triggered a Data Access Violation (`DERR`).
- **Root Cause:** The legacy interrupt-driven UART driver stored incoming bytes in `static` ring-buffer globals (`rx_buffer`, `rx_head`, `rx_tail`) residing in kernel-protected `.bss`. While the UART ISR could write in Privileged Handler Mode, `Shell` could not read from `.bss` in Unprivileged Thread Mode.
- **Fix:** Replaced the interrupt-driven software ring buffer with **cooperative polling** directly against the TM4C123's 16-byte hardware RX FIFO (`UART0_FR_R` / `UART0_DR_R`), calling `yield()` when empty. Since peripherals are mapped in MPU Region 6, this eliminated the MPU fault, saved kernel SRAM, and avoided extra SVC overhead.
</details>

<details>
<summary><b>2. HardFault Escalation During Fault Register Dumps (TX FIFO Full)</b></summary>

- **Symptom:** Printing multi-line diagnostic logs from inside `mpuFaultIsr()` escalated into a HardFault or CPU Lockup after the first 16 characters.
- **Root Cause:** `putcUart0()` called `yield()` (`SVC #0`) whenever the 16-byte hardware TX FIFO filled up. Executing `SVC` inside a fault handler of equal or higher priority is illegal on Cortex-M4.
- **Fix:** Implemented `getIpsr()` in `faults.s` (`0` in Thread Mode, non-zero in Handler Mode) and guarded `yield()` with `if (getIpsr() == 0)` so threads yield cooperatively while fault ISRs safely busy-poll the TX FIFO.
</details>

<details>
<summary><b>3. <code>isPrivileged()</code> False Negatives Inside Handler Mode</b></summary>

- **Symptom:** Kernel assertions (`if (!isPrivileged())`) failed inside `applySramAccessMask()` on the very first context switch after `startRtos()`.
- **Root Cause:** On Cortex-M4, `CONTROL.nPRIV` governs Thread Mode only and **remains `1` even after entering Privileged Handler Mode** (`SVCall` / `PendSV`). Checking `CONTROL[0]` alone misreported privileged ISRs as unprivileged.
- **Fix:** Updated `isPrivileged()` in `faults.s` to inspect `IPSR` first (immediately returning `true` in Handler Mode) before evaluating `CONTROL[0]` in Thread Mode.
</details>

<details>
<summary><b>4. Compiler Prologue/Epilogue Corrupting Inline <code>SVC</code> Calls</b></summary>

- **Symptom:** Passing arguments (`R0`, `R1`) into C functions with inline `__asm(" SVC #x")` or returning values (e.g., `mallocSvc`, `killThreadSvc`) risked register/stack corruption across optimization levels.
- **Root Cause:** The C compiler wraps inline assembly in its own prologue/epilogue and is unaware that `svCallIsr` writes return values back into `psp[0]`.
- **Fix:** Moved low-level helpers (`launchThread`, `setPsp`, `getIpsr`, `isPrivileged`) and SVC wrappers into a dedicated `faults.s` assembly file, guaranteeing exact 2-instruction `SVC #n` / `BX LR` sequences compliant with ARM AAPCS.
</details>

<details>
<summary><b>5. Fault Containment Without Halting the RTOS</b></summary>

- **Symptom:** Early fault handlers skipped faulting instructions (`PC += instrSize`) or elevated privileges globally, leaving the system corrupted or unprotected.
- **Fix:** Refactored `mpuFaultIsr`, `busFaultIsr`, and `usageFaultIsr` to snapshot and clear W1C status + pending bits (`FAULTSTAT`, `SYS_HND_CTRL`), print stack dumps, terminate only the offending thread via `killCurrentTaskFromFault()` (freeing its heap blocks and detaching it from IPC wait queues), and pend `PendSV` to resume healthy tasks.
</details>

<details>
<summary><b>6. Board-Level Hardware Pin Conflict (<code>PD0</code> &harr; <code>PB6</code>)</b></summary>

- **Issue:** On the EK-TM4C123GXL LaunchPad, factory `0 Ω` resistor `R9` shorts `PD0` (off-board Red LED) to `PB6` (Pushbutton 6).
- **Fix:** Desoldered `R9` on the board to electrically isolate the LED output from the pushbutton input.
</details>

---

## Interactive UART Shell Commands

| Command | Description |
| :--- | :--- |
| `ps` | Displays PID, thread name, fixed-point CPU% (`xx.xx%`), and sleep/IPC block state |
| `ipcs` | Displays mutex owner, priority inheritance boost (`base -> current`), and semaphore counts/wait queues |
| `pidof <name>` | Prints the hexadecimal PID (function address) of a thread |
| `kill <pid>` / `pkill <name>` | Terminates a thread by hex/decimal PID or name, freeing all owned heap blocks |
| `<name> &` | Restarts a killed thread in the background with fresh stack allocation |
| `pi <on\|off>` | Toggles Mutex Priority Inheritance at runtime |
| `preempt <on\|off>` | Toggles Preemptive vs. Cooperative scheduling at runtime |
| `sched <prio\|rr>` | Switches between Priority and Round-Robin scheduling at runtime |
| `reboot` | Flushes UART TX and triggers an ARM NVIC hardware reset (`SYSRESETREQ` + `DSB`) |
| `help` | Lists all available shell commands |

---

## Repository Structure

```text
├── rtos.c                       # System bring-up, IPC init, and 10-thread creation
├── kernel.c / kernel.h          # Scheduler, PendSV context switch, SVC #0–#17, SysTick, TIMER1 profiler
├── mm.c / mm.h                  # 512 B / 1 KiB pool heap allocator & 40-bit SRD MPU controller
├── faults.c / faults.h          # MPU, Bus, Usage, and HardFault ISRs with fault containment
├── faults.s                     # Pure ARM Thumb-2 assembly helpers & AAPCS SVC wrappers
├── shell.c / shell.h            # Interactive RTOS CLI running as an unprivileged thread
├── uart0.c / uart0.h            # Cooperative HW-FIFO UART driver & custom myUartprintf()
├── commandTerminalInterface.c   # Zero-dependency string/hex/decimal tokenizer & parser
├── tasks.c / tasks.h            # 10 demo workloads (LEDs, buttons, mutex contention, errant/uncoop tests)
├── gpio.c / gpio.h              # Bit-banded GPIO abstraction driver
└── tm4c123gh6pm_startup_ccs.c   # Vector table hooks (PendSV, SVCall, SysTick, Fault ISRs)
```
