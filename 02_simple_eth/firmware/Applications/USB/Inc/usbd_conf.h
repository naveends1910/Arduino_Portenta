#ifndef PORTENTA_USBD_CONF_H
#define PORTENTA_USBD_CONF_H

#include <stdint.h>
#include <string.h>
#include "stm32h7xx_hal.h"

#define USBD_MAX_NUM_INTERFACES        1U
#define USBD_MAX_NUM_CONFIGURATION     1U
#define USBD_MAX_STR_DESC_SIZ           0x100U
#define USBD_SELF_POWERED               0U
#define USBD_DEBUG_LEVEL                0U
#define USBD_SUPPORT_USER_STRING_DESC   0U
#define USBD_CLASS_USER_STRING_DESC    0U
#define USBD_CLASS_BOS_ENABLED          0U
#define USBD_LPM_ENABLED                0U
#define USBD_CDC_INTERVAL               16U

#define USBD_malloc(size)               USBD_static_malloc((uint32_t)(size))
#define USBD_free(pointer)              USBD_static_free((pointer))
#define USBD_memset                     memset
#define USBD_memcpy                     memcpy
#define USBD_Delay                      HAL_Delay
#define USBD_UsrLog(...)
#define USBD_ErrLog(...)
#define USBD_DbgLog(...)

void *USBD_static_malloc(uint32_t size);
void USBD_static_free(void *pointer);

#endif
