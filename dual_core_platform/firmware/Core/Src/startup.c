#include <stdint.h>
#include "stm32h747xx.h"

extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
int main(void);
void Reset_Handler(void);
void Default_Handler(void);

__attribute__((section(".isr_vector"), used, aligned(512)))
const uintptr_t g_vector_table[16] = {
    (uintptr_t)&_estack,
    (uintptr_t)Reset_Handler,
    (uintptr_t)Default_Handler,
    (uintptr_t)Default_Handler,
    (uintptr_t)Default_Handler,
    (uintptr_t)Default_Handler,
    (uintptr_t)Default_Handler,
    0U,
    0U,
    0U,
    0U,
    (uintptr_t)Default_Handler,
    (uintptr_t)Default_Handler,
    0U,
    (uintptr_t)Default_Handler,
    (uintptr_t)Default_Handler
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
