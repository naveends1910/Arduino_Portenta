#include "usb_reset_policy.h"

void usb_reset_policy_request(volatile usb_reset_policy_t *policy,
                              uint32_t baud, uint32_t now_ms)
{
    if (baud == PORTENTA_USB_TOUCH_BAUD) {
        policy->requested_at_ms = now_ms;
        policy->pending = 1U;
    }
}

void usb_reset_policy_set_dtr(volatile usb_reset_policy_t *policy,
                              uint8_t asserted)
{
    policy->dtr_asserted = (asserted != 0U) ? 1U : 0U;
}

uint8_t usb_reset_policy_should_reset(const volatile usb_reset_policy_t *policy,
                                      uint32_t now_ms)
{
    return ((policy->pending != 0U) &&
            (policy->dtr_asserted == 0U) &&
            ((uint32_t)(now_ms - policy->requested_at_ms) >=
             PORTENTA_USB_TOUCH_CLOSE_DELAY_MS)) ? 1U : 0U;
}
