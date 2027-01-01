#include <stdint.h>
#include "stm32h7xx.h"

#ifdef CORE_CM7
#include "stm32h7xx_hal_rcc.h"
#endif

/* The bootloader leaves the H7 on its reset clock tree in this test image. */
uint32_t SystemCoreClock = 64000000UL;
uint32_t SystemD2Clock = 64000000UL;
const uint8_t D1CorePrescTable[16] = {
    0U, 0U, 0U, 0U, 1U, 2U, 3U, 4U,
    1U, 2U, 3U, 4U, 6U, 7U, 8U, 9U
};

void SystemInit(void)
{
    /* Clock and peripheral ownership is explicit in the native board layer. */
}

void SystemCoreClockUpdate(void)
{
#ifdef CORE_CM7
    /* Recompute from the active RCC tree. HAL_RCC_GetHCLKFreq() updates
     * SystemD2Clock (HCLK) but SystemCoreClock must be the M7 core clock. */
    (void)HAL_RCC_GetHCLKFreq();
    SystemCoreClock = HAL_RCC_GetSysClockFreq() >>
        (D1CorePrescTable[(RCC->D1CFGR & RCC_D1CFGR_D1CPRE) >> RCC_D1CFGR_D1CPRE_Pos] & 0x1FU);
#else
    /* The M4 image does not link HAL; keep its reset-clock placeholder. */
#endif
}
