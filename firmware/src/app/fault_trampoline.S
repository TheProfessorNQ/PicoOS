#include "hardware/regs/addressmap.h"
#include "hardware/regs/sio.h"

.syntax unified
.thumb

.section .bss.picoos_fault_stack, "aw", %nobits
.align 3
picoos_fault_stack:
    .space 1024
picoos_fault_stack_top:

.section .text.picoos_fault_handlers, "ax", %progbits
.align 2

.macro PICOOS_FAULT_HANDLER name, reason
.global \name
.type \name, %function
.thumb_func
\name:
    movs r0, #\reason
    b picoos_fault_entry
.size \name, . - \name
.endm

PICOOS_FAULT_HANDLER picoos_hard_fault_handler, 1
PICOOS_FAULT_HANDLER picoos_memory_fault_handler, 2
PICOOS_FAULT_HANDLER picoos_bus_fault_handler, 3
PICOOS_FAULT_HANDLER picoos_usage_fault_handler, 4
PICOOS_FAULT_HANDLER picoos_secure_fault_handler, 5

.type picoos_fault_entry, %function
.thumb_func
picoos_fault_entry:
    cpsid i
    tst lr, #4
    ite eq
    mrseq r1, msp
    mrsne r1, psp
    ldr r2, =picoos_fault_stack_top
    ldr r3, =SIO_BASE
    ldr r3, [r3, #SIO_CPUID_OFFSET]
    sub r2, r2, r3, lsl #9
    movs r3, #0
    msr msplim, r3
    mov sp, r2
    b picoos_record_fault
.size picoos_fault_entry, . - picoos_fault_entry
