#ifndef PORTENTA_USB_CONSOLE_H
#define PORTENTA_USB_CONSOLE_H

#include <stdint.h>

void UsbConsole_Init(uint8_t clock_ok);
void UsbConsole_Poll(void);

#endif
