.section .text.boot
.global _start

_start:
    // Mask interrupts
    msr DAIFSet, #0xf
    #ldr x0, =0x01000000
    #ldr x1, =0xdeadbeef
    #str x1,[x0] 
    // Set up stack (defined in linker)
   
    ldr x0, =_stack_top
    mov sp, x0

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

    bl main

hang2:
    wfe
    b hang2


mmu_init:
    // MAIR: Attr0 = Normal WB WA
    mov x0, #0xff
    msr MAIR_EL1, x0

    // TCR: 64 KB granule, 48-bit VA, inner shareable
    mov x0, #( (64-48) << 0 ) | (0b01 << 14) | (0b11 << 12) | (0b01 << 10) | (0b01 << 8)
    msr TCR_EL1, x0
    isb

    // TTBR0
    ldr x0, =level1_table
    msr TTBR0_EL1, x0
    isb

    // Enable MMU + caches
    mrs x0, SCTLR_EL1
    orr x0, x0, #(1 << 0)   // MMU
    orr x0, x0, #(1 << 2)   // D-cache
    orr x0, x0, #(1 << 12)  // I-cache
    msr SCTLR_EL1, x0
    isb

    // THIS WILL NOW EXECUTE
    ldr x0, =0x84000009
    hvc #0
    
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

.equ DESC_VALID, (1 << 0)
.equ DESC_BLOCK, (1 << 1)
.equ DESC_AF,    (1 << 10)
.equ SH_INNER,   (3 << 8)
.equ ATTR_NORMAL,(0 << 2)

.align 12
.global level1_table

level1_table:
    .quad (0x00000000 | DESC_VALID | DESC_BLOCK | DESC_AF | SH_INNER | ATTR_NORMAL)
    //.quad 0x0000000000000403  // Block entry: AF=1, SH=Inner, AttrIdx=0