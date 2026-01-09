#include "arm_pte_v8.h"
#include "arm_cr.h"

.section .text.boot
.global _start

.macro pcrel, reg, sym
	adrp	\reg, \sym
	add		\reg, \reg, :lo12:\sym
.endm


_start:
    // Mask interrupts
    msr DAIFSet, #0xf
    #ldr x0, =0x01000000
    #ldr x1, =0xdeadbeef
    #str x1,[x0] 
    // Set up stack (defined in linker)

    // Check current EL
    mrs x0, CurrentEL
    lsr x0, x0, #2        // EL number

    cmp x0, #2
    b.eq from_el2
    cmp x0, #1
    b.eq from_el1

hang:
    wfe
    b hang

from_el2:
    // Enable EL1 access to timers, PMU
    mov x0, #(1 << 0)     // EL1 access
    msr CNTHCTL_EL2, x0
    msr CNTVOFF_EL2, xzr

    // Enable PMU access from EL1
    mov x0, #(1 << 0)
    msr PMUSERENR_EL0, x0

    // Set EL1 execution state
    mov x0, #(1 << 31)    // AArch64
    msr HCR_EL2, x0

    // SPSR for EL1
    mov x0, #0x3C5        // Mask interrupts, EL1h
    msr SPSR_EL2, x0

    adr x0, from_el1
    msr ELR_EL2, x0
    eret

from_el1:
    
    // Enable PMU
    bl enable_pmu

    // Setup MMU
    bl mmu_init
    bl test

    msr		SPSel, #1
    ldr x0, =_stack_top
    mov sp, x0

    # stp	x29, x30, [sp, #-48]!
    
    # ldr x0, =0x84000009   // PSCI_SYSTEM_RESET
    # hvc #0

    bl main

hang2:
    wfe
    b hang2


mmu_init:
    pcrel	x0, pagetable_l1
	msr		TTBR0_EL1, x0
	msr		TTBR1_EL1, xzr

	/* TCR: single adspace, 3 level page tables each, 4K page size */
	ldr		x0, =(32<< 0) | /* T0SZ:  3 level page tables, 32 bit VA */ \
	             ( 1<< 8) | /* IRGN0: write-back with write-allocate */ \
	             ( 1<<10) | /* ORGN0: write-back with write-allocate */ \
	             ( 3<<12) | /* SH0:   inner shareable */ \
	             ( 0<<14) | /* TG0:   4K granule */ \
	             (32<<16) | /* T1SZ:  3 level page tables, 32 bit VA */ \
	             ( 1<<23) | /* EPD1:  disable table walk using TTBR1_EL1 */ \
	             ( 1<<24) | /* IRGN1: write-back with write-allocate */ \
	             ( 1<<26) | /* ORGN1: write-back with write-allocate */ \
	             ( 3<<28) | /* SH1:   inner shareable */ \
	             ( 2<<30) | /* TG1:   4K granule */ \
	             ( 5<<32) | /* IPS:   48-bit intermediate physical addresses */ \
	             ( 1<<36)   /* AS:    16-bit ASID size */
	msr		TCR_EL1, x0
	ldr		x0, =(MAIR1_DEFAULT << 32 | MAIR0_DEFAULT)
	msr		MAIR_EL1, x0

	/* invalidate instruction cache and TLB for EL1 */
	ic		IALLU
	tlbi	VMALLE1
	dsb		sy
	isb

	ldr		w0, =0x30d50800 |  /* RES1 bits */ \
	             SCTLR_M    |  /* MMU */ \
	             SCTLR_A    |  /* strict alignment */ \
	             SCTLR_C    |  /* data cache */ \
	             SCTLR_SA   |  /* stack alignment check */ \
	             SCTLR_I      /* instruction cache */
	msr		SCTLR_EL1, x0			/* set SCTLR_EL1 */
	isb

    ret
    
enable_pmu:
    // Enable PMU counters
    mov x0, #(1 << 0)
    msr PMCR_EL0, x0

    // Enable cycle counter
    mov x0, #(1 << 31)
    msr PMCNTENSET_EL0, x0

    // Allow EL0 access
    mov x0, #1
    msr PMUSERENR_EL0, x0

    isb
    ret

test:
    pcrel x0, testString
    mov x1, xzr
    mov x2, xzr
    mov x3, xzr

while_1:
    ldrb w1, [x0]             //Load byte from string
    add x0,x0,#1

    cmp w1,#0
    b.eq  2f

    mov x2, #0xFF1A0000             //Is uart occupied
    mov x4, 0x5                //LSR's Address

1:                              //While transmit queue not empty
    ldr w3, [x2, x4 ,LSL#2]
    and x3, x3, #0x20           //UART_LSR_THRE
    cmp x3, #0
    b.eq 1b

    movk x2, 0x0                //RBR's address
    str w1, [x2]
    b while_1

2:  
    ret
    
    


.equ DESC_VALID, (1 << 0)
.equ DESC_BLOCK, (1 << 1)
.equ DESC_AF,    (1 << 10)
.equ SH_INNER,   (3 << 8)
.equ ATTR_NORMAL,(0 << 2)

.align 12
.global level1_table

pagetable_l1:
    .quad 0x00000000 | 0x71d /* code and data (cached normal memory) */
	.quad 0x40000000 | 0x71d /* code and data (cached normal memory) */
	.quad 0x80000000 | 0x71d /* code and data (cached normal memory) */
	.quad 0xc0000000 | 0xc05 /* devices (unshared device) */


.section .rodata
testString:    .asciz   "Test"