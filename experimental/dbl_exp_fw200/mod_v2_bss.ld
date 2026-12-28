SECTIONS
{
    . = 0;
    .text : {
        *(.text.arri_life)
        *(.text*)
        *(.rodata*)
        *(.data*)
        . = ALIGN(4);
    }
    PROVIDE_HIDDEN(__smod_bss = .);
    .bss : {
        *(.bss.zvccfg)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
    }
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) *(.note*) *(.got*) }
}