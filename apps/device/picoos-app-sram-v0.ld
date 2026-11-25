OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(picoos_app_entry)

/*
 * The SRAM alternative deliberately uses a fixed 96 KiB/96 KiB split.  This
 * keeps the image relocation-free while allowing PicoOS to select it without
 * changing application source.  Applications that outgrow either half retain
 * the ordinary XIP image in the same .capp package.
 */
MEMORY
{
    CODE (rx)  : ORIGIN = 0x20050000, LENGTH = 0x00018000
    RAM  (rwx) : ORIGIN = 0x20068000, LENGTH = 0x00018000
}

PHDRS
{
    code PT_LOAD FLAGS(5);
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
    } > CODE :code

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
