OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(picoos_app_entry)

MEMORY
{
    XIP (rx)  : ORIGIN = 0x10180000, LENGTH = 0x00280000
    RAM (rwx) : ORIGIN = 0x20050000, LENGTH = 0x00030000
}

PHDRS
{
    xip PT_LOAD FLAGS(5);
    ram PT_LOAD FLAGS(6);
}

SECTIONS
{
    .text : ALIGN(4)
    {
        KEEP(*(.text.picoos_app_entry))
        KEEP(*(.text.calc_main))
        *(.text*)
        *(.rodata*)
        *(.glue_7*)
        *(.glue_7t*)
        *(.ARM.extab*)
        *(.ARM.exidx*)
        . = ALIGN(4);
        __preinit_array_start = .;
        KEEP(*(.preinit_array))
        KEEP(*(SORT(.preinit_array.*)))
        __preinit_array_end = .;
        __init_array_start = .;
        KEEP(*(.init_array))
        KEEP(*(SORT(.init_array.*)))
        __init_array_end = .;
        __fini_array_start = .;
        KEEP(*(.fini_array))
        KEEP(*(SORT(.fini_array.*)))
        __fini_array_end = .;
        . = ALIGN(4);
    } > XIP :xip

    .data : ALIGN(8)
    {
        *(.data*)
        . = ALIGN(8);
    } > RAM :ram

    .bss (NOLOAD) : ALIGN(8)
    {
        *(.bss*)
        *(COMMON)
        . = ALIGN(8);
    } > RAM :ram

    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}
