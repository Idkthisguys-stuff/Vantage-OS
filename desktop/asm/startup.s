.section ".text"

.global _start_env

_start_env:
    ldr x0, =__bss_start
    ldr x1, =__bss_end

1:
    cmp x0, x1
    b.hs 2f
    str xzr, [x0], #8
    b 1b

2:
    bl main
    mov x0, #0
    mov x8, #18
    svc #0

3:
    wfe
    b 3b
    