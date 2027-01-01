#ifndef PORTENTA_USB_CDC_H
#define PORTENTA_USB_CDC_H

#include <stdint.h>

uint8_t PortentaUsbCdc_Init(void);
void PortentaUsbCdc_Poll(void);
uint8_t PortentaUsbCdc_GetStatus(void);
uint8_t PortentaUsbCdc_ReadByte(uint8_t *byte);
uint8_t PortentaUsbCdc_Write(const uint8_t *bytes, uint32_t length);

/* Blocking bulk send straight from `bytes` (no ring copy); used for frames. */
uint8_t PortentaUsbCdc_WriteBlocking(const uint8_t *bytes, uint32_t length,
                                     uint32_t timeout_ms);

#endif
