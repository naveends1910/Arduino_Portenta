#ifndef PORTENTA_USB_RESET_POLICY_H
#define PORTENTA_USB_RESET_POLICY_H

#include <stdint.h>

#define PORTENTA_USB_TOUCH_BAUD 1200U
#define PORTENTA_USB_TOUCH_CLOSE_DELAY_MS 200U

typedef struct {
    uint32_t requested_at_ms;
    uint8_t pending;
    uint8_t dtr_asserted;
} usb_reset_policy_t;

void usb_reset_policy_request(volatile usb_reset_policy_t *policy,
                              uint32_t baud, uint32_t now_ms);
void usb_reset_policy_set_dtr(volatile usb_reset_policy_t *policy,
                              uint8_t asserted);
uint8_t usb_reset_policy_should_reset(const volatile usb_reset_policy_t *policy,
                                      uint32_t now_ms);

#endif
