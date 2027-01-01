#include "platform_m4.h"
#include "shared_mailbox.h"

#define REQUEST_TYPE 1U
#define RESPONSE_TYPE 2U
#define REQUEST_TAG 0xA7U
#define RESPONSE_TAG 0x4DU

int main(void)
{
    PlatformM4_Init();
    uint8_t input[8];
    uint8_t output[4] = {RESPONSE_TAG, 0U, 0U, 0U};

    for (;;) {
        uint8_t type = 0U;
        uint32_t sequence = 0U;
        uint16_t length = 0U;
        if (capstone_mailbox_receive(&g_capstone_mailbox.m7_to_m4, &type,
                                     &sequence, input, sizeof(input), &length) ==
            CAPSTONE_MAILBOX_OK) {
            if ((type == REQUEST_TYPE) && (length == 4U) &&
                (input[0] == REQUEST_TAG)) {
                if (capstone_mailbox_send(&g_capstone_mailbox.m4_to_m7,
                                          RESPONSE_TYPE, sequence, output,
                                          sizeof(output)) == CAPSTONE_MAILBOX_OK) {
                    PlatformM4_ToggleRed();
                }
            }
        }
    }
}
