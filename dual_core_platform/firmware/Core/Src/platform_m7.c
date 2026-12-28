#include "platform_m7.h"
#include "stm32h747xx.h"

#define LED_RED_PIN 5U
#define LED_GREEN_PIN 6U
#define LED_BLUE_PIN 7U
#define M4_FLASH_BASE 0x08100000U

static void led_write(uint32_t pin, uint8_t on)
{
    const uint32_t mask = 1UL << pin;
    GPIOK->BSRR = (on != 0U) ? (mask << 16U) : mask; /* active-low LEDs */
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
