#ifndef PORTENTA_BOARD_H
#define PORTENTA_BOARD_H

#include <stdint.h>

enum {
    PORTENTA_LED_RED_PIN = 5U,
    PORTENTA_LED_GREEN_PIN = 6U,
    PORTENTA_LED_BLUE_PIN = 7U,
    PORTENTA_M4_FLASH_BASE = 0x08100000U
};

void Board_InitLeds(void);
void Board_SetLed(uint32_t pin, uint8_t on);
void Board_ToggleLed(uint32_t pin);
void Board_StartM4(void);
uint32_t Board_GetCycleCount(void);
void Board_EnableCycleCounter(void);
void Board_DelayCycles(uint32_t cycles);

void Board_EnableCaches(void);
uint8_t Board_ConfigureClocks400(void);

#endif
