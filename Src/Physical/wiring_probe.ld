/* wiring_probe.c runs from SRAM; its results lie at a fixed address for the debugger. */
MEMORY
{
  CODE    (rwx) : ORIGIN = 0x20000000, LENGTH = 96K
  RESULTS (rw)  : ORIGIN = 0x20018000, LENGTH = 4K
}
_estack = 0x20017FF0;
ENTRY(Reset_Handler)
SECTIONS
{
  .vectors : { KEEP(*(.vectors)) } > CODE
  .text    : { *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); } > CODE
  .bss     : { *(.bss*) *(COMMON) } > CODE
  .results (NOLOAD) : { *(.results) } > RESULTS
}
