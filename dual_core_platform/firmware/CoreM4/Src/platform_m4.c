#include "platform_m4.h"
#include "stm32h747xx.h"

#define LED_RED_PIN 5U

void PlatformM4_Init(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOKEN;
    (void)RCC->AHB4ENR;
    GPIOK->MODER = (GPIOK->MODER & ~(3UL << (LED_RED_PIN * 2U))) |
                   (1UL << (LED_RED_PIN * 2U));
    GPIOK->OTYPER &= ~(1UL << LED_RED_PIN);
    GPIOK->BSRR = 1UL << LED_RED_PIN; /* active-low off */
}

void PlatformM4_ToggleRed(void)
{
    GPIOK->ODR = GPIOK->ODR ^ (1UL << LED_RED_PIN);
}
