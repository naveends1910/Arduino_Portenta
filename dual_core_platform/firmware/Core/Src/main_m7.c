#include "platform_m7.h"
#include "shared_mailbox.h"
#include "stm32h747xx.h"

#define REQUEST_TYPE 1U
#define RESPONSE_TYPE 2U
#define REQUEST_TAG 0xA7U
#define RESPONSE_TAG 0x4DU

static uint8_t g_payload[8];

int main(void)
{
    PlatformM7_Init();
    capstone_mailbox_init(&g_capstone_mailbox);
    __DMB();
    PlatformM7_StartM4();

    uint32_t sequence = 0U;
    for (;;) {
        g_payload[0] = REQUEST_TAG;
        g_payload[1] = 0U;
        g_payload[2] = 0U;
        g_payload[3] = 0U;
        if (capstone_mailbox_send(&g_capstone_mailbox.m7_to_m4, REQUEST_TYPE,
                                  sequence, g_payload, 4U) == CAPSTONE_MAILBOX_OK) {
            ++sequence;
        }

        uint8_t type = 0U;
        uint32_t reply_sequence = 0U;
        uint16_t length = 0U;
        if ((capstone_mailbox_receive(&g_capstone_mailbox.m4_to_m7, &type,
                                      &reply_sequence, g_payload, sizeof(g_payload),
                                      &length) == CAPSTONE_MAILBOX_OK) &&
            (type == RESPONSE_TYPE) && (length == 4U) &&
            (g_payload[0] == RESPONSE_TAG)) {
            PlatformM7_ToggleGreen();
            (void)reply_sequence;
        }
        PlatformM7_ToggleBlue();
    }
}
