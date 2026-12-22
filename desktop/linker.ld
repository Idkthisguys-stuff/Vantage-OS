ENTRY(_start_env)

PHDRS {
    text PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
}

SECTIONS {
    . = 0x100000040;

    .text : {
        *(.text*)
    } :text

    . = ALIGN(4096);
    .rodata : {
        *(.rodata*)
    } :rodata

    . = ALIGN(4096);
    .data : {
        *(.data*)
        *(.got*)
    } :data

    .bss : ALIGN(16) {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(8);
        __bss_end = .;
    } :data

    /DISCARD/ : { *(.eh_frame*) *(.note*) }
}