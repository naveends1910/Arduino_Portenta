#include "platform_m7.h"
#include "stm32h747xx.h"
#include "stm32h7xx_hal.h"

#define LED_RED_PIN 5U
#define LED_GREEN_PIN 6U
#define LED_BLUE_PIN 7U
#define M4_FLASH_BASE 0x08100000U

static void led_write(uint32_t pin, uint8_t on)
{
    const uint32_t mask = 1UL << pin;
    GPIOK->BSRR = (on != 0U) ? (mask << 16U) : mask;  
}

static void led_init(uint32_t pin)
{
    const uint32_t shift = pin * 2U;
    GPIOK->MODER = (GPIOK->MODER & ~(3UL << shift)) | (1UL << shift);
    GPIOK->OTYPER &= ~(1UL << pin);
    led_write(pin, 0U);
}

void PlatformM7_Init(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOKEN;
    (void)RCC->AHB4ENR;
    led_init(LED_BLUE_PIN);
    led_init(LED_GREEN_PIN);
}

/* Ported from the known-good platform reference board clock setup. */
uint8_t PlatformM7_ConfigureClock(void)
{
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    while (__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY) == 0U) { }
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
    clocks.SYSCLKSource = RCC_SYSCLKSOURCE_HSE;
    if (HAL_RCC_ClockConfig(&clocks, FLASH_LATENCY_2) != HAL_OK) return 0U;
    osc.OscillatorType = RCC_OSCILLATORTYPE_NONE;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 5U;
    osc.PLL.PLLN = 160U;
    osc.PLL.PLLP = 2U;
    osc.PLL.PLLQ = 4U;
    osc.PLL.PLLR = 2U;
    osc.PLL.PLLRGE = RCC_PLL1VCIRANGE_2;
    osc.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
    osc.PLL.PLLFRACN = 0U;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) return 0U;
    clocks.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    if (HAL_RCC_ClockConfig(&clocks, FLASH_LATENCY_2) != HAL_OK) return 0U;
    SystemCoreClockUpdate();
    return 1U;
}

static void configure_noncacheable_region(uint8_t number, uint32_t base, uint8_t size)
{
    MPU_Region_InitTypeDef region = {0};
    region.Enable = MPU_REGION_ENABLE;
    region.Number = number;
    region.BaseAddress = base;
    region.Size = size;
    region.SubRegionDisable = 0U;
    region.TypeExtField = MPU_TEX_LEVEL1;
    region.AccessPermission = MPU_REGION_FULL_ACCESS;
    region.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    region.IsShareable = MPU_ACCESS_SHAREABLE;
    region.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    region.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    HAL_MPU_ConfigRegion(&region);
}

void PlatformM7_EnableCaches(void)
{
    HAL_MPU_Disable();
    configure_noncacheable_region(MPU_REGION_NUMBER0, 0x30000000U, MPU_REGION_SIZE_32KB);
    configure_noncacheable_region(MPU_REGION_NUMBER1, 0x38000000U, MPU_REGION_SIZE_64KB);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
    SCB_EnableICache();
    SCB_EnableDCache();
}

void PlatformM7_StartM4(void)
{
    RCC->APB4ENR |= RCC_APB4ENR_SYSCFGEN;
    (void)RCC->APB4ENR;
    const uint32_t address_field = (M4_FLASH_BASE >> 16U) << 16U;
    SYSCFG->UR3 = (SYSCFG->UR3 & 0x0000FFFFUL) | address_field;
    __DSB();
    __ISB();
    RCC->GCR |= RCC_GCR_BOOT_C2;
    __DSB();
    __ISB();
}

void PlatformM7_ToggleBlue(void)
{
    GPIOK->ODR = GPIOK->ODR ^ (1UL << LED_BLUE_PIN);
}

void PlatformM7_ToggleGreen(void)
{
    GPIOK->ODR = GPIOK->ODR ^ (1UL << LED_GREEN_PIN);
}

void PlatformM7_SetGreen(uint8_t on)
{
    led_write(LED_GREEN_PIN, on);
}
