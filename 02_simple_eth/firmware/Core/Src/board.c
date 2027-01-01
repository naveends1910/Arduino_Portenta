#include "board.h"
#include "stm32h747xx.h"
#include "stm32h7xx_hal.h"

static void gpio_write(uint32_t pin, uint8_t high)
{
    const uint32_t bit = 1UL << pin;
    GPIOK->BSRR = high != 0U ? bit : (bit << 16U);
}

void Board_InitLeds(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOKEN;
    (void)RCC->AHB4ENR;
    GPIOK->MODER &= ~((3UL << (PORTENTA_LED_RED_PIN * 2U)) |
                      (3UL << (PORTENTA_LED_GREEN_PIN * 2U)) |
                      (3UL << (PORTENTA_LED_BLUE_PIN * 2U)));
    GPIOK->MODER |= ((1UL << (PORTENTA_LED_RED_PIN * 2U)) |
                     (1UL << (PORTENTA_LED_GREEN_PIN * 2U)) |
                     (1UL << (PORTENTA_LED_BLUE_PIN * 2U)));
    GPIOK->OTYPER &= ~((1UL << PORTENTA_LED_RED_PIN) |
                       (1UL << PORTENTA_LED_GREEN_PIN) |
                       (1UL << PORTENTA_LED_BLUE_PIN));
    GPIOK->OSPEEDR |= ((2UL << (PORTENTA_LED_RED_PIN * 2U)) |
                       (2UL << (PORTENTA_LED_GREEN_PIN * 2U)) |
                       (2UL << (PORTENTA_LED_BLUE_PIN * 2U)));

    /* Portenta H7 RGB channels are active-low. Keep all channels off at boot. */
    gpio_write(PORTENTA_LED_RED_PIN, 1U);
    gpio_write(PORTENTA_LED_GREEN_PIN, 1U);
    gpio_write(PORTENTA_LED_BLUE_PIN, 1U);
}

void Board_SetLed(uint32_t pin, uint8_t on)
{
    gpio_write(pin, on == 0U ? 1U : 0U);
}

void Board_ToggleLed(uint32_t pin)
{
    const uint32_t is_high = (GPIOK->ODR >> pin) & 1UL;
    gpio_write(pin, is_high == 0U ? 1U : 0U);
}

void Board_StartM4(void)
{
    RCC->APB4ENR |= RCC_APB4ENR_SYSCFGEN;
    (void)RCC->APB4ENR;

    /* UR3[31:16] is BCM4_ADD0; the M4 boot address is 64-KiB aligned. */
    const uint32_t address_field = (PORTENTA_M4_FLASH_BASE >> 16U) << 16U;
    SYSCFG->UR3 = (SYSCFG->UR3 & 0x0000FFFFUL) | address_field;
    __DSB();
    __ISB();

    /* Release the Cortex-M4 from reset at the configured flash vector table. */
    RCC->GCR |= RCC_GCR_BOOT_C2;
    __DSB();
    __ISB();
}

void Board_EnableCycleCounter(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t Board_GetCycleCount(void)
{
    return DWT->CYCCNT;
}

void Board_DelayCycles(uint32_t cycles)
{
    const uint32_t start = Board_GetCycleCount();
    while ((uint32_t)(Board_GetCycleCount() - start) < cycles) {
        __NOP();
    }
}

/* Cache/MPU policy (see docs/decisions/ADR-0009). The Cortex-M7 D-cache is
 * write-back; any buffer a DMA master or the other core touches must either
 * be non-cacheable or be cleaned/invalidated explicitly by its driver. */
static void mpu_region(uint8_t number, uint32_t base, uint8_t size)
{
    MPU_Region_InitTypeDef region = {0};
    region.Enable = MPU_REGION_ENABLE;
    region.Number = number;
    region.BaseAddress = base;
    region.Size = size;
    region.SubRegionDisable = 0x00U;
    region.TypeExtField = MPU_TEX_LEVEL1;               /* normal memory */
    region.AccessPermission = MPU_REGION_FULL_ACCESS;
    region.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    region.IsShareable = MPU_ACCESS_SHAREABLE;
    region.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    region.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    HAL_MPU_ConfigRegion(&region);
}

void Board_EnableCaches(void)
{
    HAL_MPU_Disable();
    /* Region 0: Ethernet DMA descriptors + RX buffers (.eth_dma, linker
     * places it first in D2 SRAM and asserts it fits in 32 KiB). */
    mpu_region(MPU_REGION_NUMBER0, 0x30000000U, MPU_REGION_SIZE_32KB);
    /* Region 1: SRAM4 inter-core mailbox shared with the M4 (no M4 cache
     * snooping exists, so M7 must not cache it). */
    mpu_region(MPU_REGION_NUMBER1, 0x38000000U, MPU_REGION_SIZE_64KB);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
    SCB_EnableICache();
    SCB_EnableDCache();
}

/* Clock tree ownership (ADR-0010). The Arduino bootloader leaves SYSCLK at
 * 100 MHz (HCLK 50 MHz). Raise to SYSCLK 400 MHz / HCLK 200 MHz at VOS1,
 * which needs no overdrive. Sequence: VOS1 -> SYSCLK on HSE -> reprogram
 * PLL1 -> flash 2 WS -> SYSCLK on PLL1. Returns 1 on success; on any failure
 * the previous (working) tree is left in place. */
uint8_t Board_ConfigureClocks400(void)
{
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    while (__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY) == 0U) {
    }
    RCC_ClkInitTypeDef clocks = {0};
    clocks.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_D1PCLK1 |
                       RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_D3PCLK1;
    clocks.SYSCLKDivider = RCC_SYSCLK_DIV1;
    clocks.AHBCLKDivider = RCC_HCLK_DIV2;
    clocks.APB3CLKDivider = RCC_APB3_DIV2;
    clocks.APB1CLKDivider = RCC_APB1_DIV2;
    clocks.APB2CLKDivider = RCC_APB2_DIV2;
    clocks.APB4CLKDivider = RCC_APB4_DIV2;

    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_NONE;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) return 0U;
    clocks.SYSCLKSource = RCC_SYSCLKSOURCE_HSE;          /* step off PLL1 */
    if (HAL_RCC_ClockConfig(&clocks, FLASH_LATENCY_2) != HAL_OK) return 0U;

    osc.OscillatorType = RCC_OSCILLATORTYPE_NONE;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 5U;            /* 25 MHz / 5 = 5 MHz reference */
    osc.PLL.PLLN = 160U;          /* VCO 800 MHz */
    osc.PLL.PLLP = 2U;            /* 400 MHz SYSCLK */
    osc.PLL.PLLQ = 4U;            /* 200 MHz */
    osc.PLL.PLLR = 2U;
    osc.PLL.PLLRGE = RCC_PLL1VCIRANGE_2;   /* 4..8 MHz input */
    osc.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
    osc.PLL.PLLFRACN = 0U;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) return 0U;
    clocks.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    if (HAL_RCC_ClockConfig(&clocks, FLASH_LATENCY_2) != HAL_OK) return 0U;
    SystemCoreClockUpdate();
    return 1U;
}
