#ifndef PLATFORM_M7_H
#define PLATFORM_M7_H
#include <stdint.h>
void PlatformM7_Init(void);
uint8_t PlatformM7_ConfigureClock(void);
void PlatformM7_EnableCaches(void);
void PlatformM7_StartM4(void);
void PlatformM7_ToggleBlue(void);
void PlatformM7_ToggleGreen(void);
void PlatformM7_SetGreen(uint8_t on);
#endif
