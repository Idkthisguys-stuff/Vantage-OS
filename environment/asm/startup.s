.section ".text"

.global _start_env

_start_env:
    msr sp_el0, x1
    msr elr_el1, x0
    mov x2, #0
    msr spsr_el1, x2
    isb
    eret
    bl main