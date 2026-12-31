#include <stdint.h>
#include "stm32h747xx.h"

extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
int main(void);
void Reset_Handler(void);
void Default_Handler(void);
#ifdef CORE_CM7
void SysTick_Handler(void);
void DCMI_IRQHandler(void);
void DMA2_Stream3_IRQHandler(void);
#endif

__attribute__((section(".isr_vector"), used, aligned(512)))
const uintptr_t g_vector_table[166] = {
    [0] = (uintptr_t)&_estack,
    [1] = (uintptr_t)Reset_Handler,
    [2] = (uintptr_t)Default_Handler,
    [3] = (uintptr_t)Default_Handler,
    [4] = (uintptr_t)Default_Handler,
    [5] = (uintptr_t)Default_Handler,
    [6] = (uintptr_t)Default_Handler,
    [11] = (uintptr_t)Default_Handler,
    [12] = (uintptr_t)Default_Handler,
    [14] = (uintptr_t)Default_Handler,
#ifdef CORE_CM7
    [15] = (uintptr_t)SysTick_Handler,
    [16 + 59] = (uintptr_t)DMA2_Stream3_IRQHandler,
    [16 + 78] = (uintptr_t)DCMI_IRQHandler,
#else
    [15] = (uintptr_t)Default_Handler,
#endif
};

void Default_Handler(void)
{
    for (;;) {
        __WFI();
    }
}

void Reset_Handler(void)
{
    __disable_irq();
    SCB->CPACR |= (3UL << 20U) | (3UL << 22U);
    __DSB();
    __ISB();
#ifdef CORE_CM7
    if ((SCB->CCR & SCB_CCR_IC_Msk) != 0U) SCB_DisableICache();
    if ((SCB->CCR & SCB_CCR_DC_Msk) != 0U) SCB_DisableDCache();
#endif
    SCB->VTOR = (uint32_t)(uintptr_t)g_vector_table;
    __DSB();
    __ISB();

    uint32_t *source = &_sidata;
    for (uint32_t *destination = &_sdata; destination < &_edata; ++destination) {
        *destination = *source++;
    }
    for (uint32_t *destination = &_sbss; destination < &_ebss; ++destination) {
        *destination = 0U;
    }
    (void)main();
    for (;;) {
        __WFI();
    }
}
