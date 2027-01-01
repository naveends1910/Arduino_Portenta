ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08040000, LENGTH = 0x000C0000
  RAM   (xrw) : ORIGIN = 0x24000000, LENGTH = 0x00078000   /* top 32 KiB = M4 (ADR-0015) */
  D2RAM (xrw) : ORIGIN = 0x30000000, LENGTH = 0x00048000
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
  ASSERT(_end + _Min_Stack_Size <= _estack, "M7 RAM overflow")
  ASSERT(_estack <= 0x24078000, "M7 RAM overlaps the M4 partition (ADR-0015)")
  ASSERT(SIZEOF(.isr_vector) >= 64, "M7 vector table is missing")

  .eth_dma (NOLOAD) : ALIGN(32)
  {
    __eth_dma_start__ = .;
    KEEP(*(.eth_dma))
    . = ALIGN(32);
    __eth_dma_end__ = .;
  } > D2RAM

  .frame_dma (NOLOAD) : ALIGN(0x8000)
  {
    KEEP(*(.frame_dma))
    . = ALIGN(32);
  } > D2RAM
  ASSERT(__eth_dma_start__ == ORIGIN(D2RAM) && SIZEOF(.eth_dma) <= 0x8000, "ETH DMA must fit MPU non-cacheable region 0 (32 KiB at D2 SRAM base)")
  ASSERT(SIZEOF(.eth_dma) + SIZEOF(.frame_dma) <= LENGTH(D2RAM), "M7 D2 SRAM (Ethernet + frame DMA) overflow")

  .shared_sram4 (NOLOAD) : ALIGN(32)
  {
    __shared_sram4_start__ = .;
    KEEP(*(.shared_sram4))
    . = ALIGN(32);
    __shared_sram4_end__ = .;
  } > SRAM4

  ASSERT(SIZEOF(.shared_sram4) <= LENGTH(SRAM4), "M7 SRAM4 overflow")
}
