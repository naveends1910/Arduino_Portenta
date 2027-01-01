ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08100000, LENGTH = 0x00100000
  /* System memory map (docs/decisions/ADR-0015): the M4 owns the top 32 KiB
   * of AXI SRAM. NOT D2 SRAM (0x10000000 alias = 0x30000000): the M7 owns
   * all of D2 for Ethernet DMA rings and camera frames. The two images are
   * linked separately, so this partition is the only thing keeping them apart. */
  RAM   (xrw) : ORIGIN = 0x24078000, LENGTH = 0x00008000
  SRAM4 (xrw) : ORIGIN = 0x38000000, LENGTH = 0x00010000
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
_Min_Stack_Size = 0x1000;

SECTIONS
{
  .isr_vector ORIGIN(FLASH) : ALIGN(512)
  {
    KEEP(*(.isr_vector))
  } > FLASH

  .text :
  {
    . = ALIGN(4);
    *(.text*)
    *(.rodata*)
    KEEP(*(.init))
    KEEP(*(.fini))
    . = ALIGN(4);
  } > FLASH

  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FLASH
  .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH

  _etext = ALIGN(LOADADDR(.ARM.exidx) + SIZEOF(.ARM.exidx), 4);
  _sidata = LOADADDR(.data);
  .data : AT(_etext)
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM

  .bss (NOLOAD) :
  {
    . = ALIGN(8);
    _sbss = .;
    *(.bss*) *(COMMON)
    . = ALIGN(8);
    _ebss = .;
  } > RAM

  . = ALIGN(8);
  _end = .;
  ASSERT(_end + _Min_Stack_Size <= _estack, "M4 RAM overflow")
  ASSERT(ORIGIN(RAM) == 0x24078000, "M4 RAM must stay in its ADR-0015 partition")
  ASSERT(SIZEOF(.isr_vector) >= 64, "M4 vector table is missing")

  .shared_sram4 (NOLOAD) : ALIGN(32)
  {
    __shared_sram4_start__ = .;
    KEEP(*(.shared_sram4))
    . = ALIGN(32);
    __shared_sram4_end__ = .;
  } > SRAM4

  ASSERT(SIZEOF(.shared_sram4) <= LENGTH(SRAM4), "M4 SRAM4 overflow")
}
