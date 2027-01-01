#include <stdint.h>
#include "stm32h7xx_hal.h"

uint32_t SystemCoreClock = 64000000U;
uint32_t SystemD2Clock = 64000000U;
const uint8_t D1CorePrescTable[16] = {0U, 0U, 0U, 0U, 1U, 2U, 3U, 4U,
                                      1U, 2U, 3U, 4U, 6U, 7U, 8U, 9U};

void SystemCoreClockUpdate(void)
{
    (void)HAL_RCC_GetHCLKFreq();
    SystemCoreClock = HAL_RCC_GetSysClockFreq() >>
        (D1CorePrescTable[(RCC->D1CFGR & RCC_D1CFGR_D1CPRE) >> RCC_D1CFGR_D1CPRE_Pos] & 0x1FU);
}
