ENTRY(_start_env)

SECTIONS {
    . = 0x00400000;

    .text : {
        *(.text*)
    }

    .rodata : {
        *(.rodata*)
    }

    .data : {
        *(.data*)
    }

    . = ALIGN(8);
    __bss_start = .;
    .bss : {
        *(.bss*)
        *(COMMON)
    }

    . = ALIGN(8);
    __bss_end = .;
}