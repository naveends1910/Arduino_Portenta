#include "board.h"
#include "shared_mailbox.h"
#include "native_ethernet.h"
#include "usb_cdc.h"
#include "ethernet_console.h"
#include "stm32h7xx_hal.h"

void SysTick_Handler(void) { HAL_IncTick(); }

int main(void)
{
    __disable_irq();
    Board_InitLeds();
    SystemCoreClockUpdate();
    HAL_Init();
    (void)Board_ConfigureClocks400();
    (void)PortentaUsbCdc_Init();
    Board_EnableCycleCounter();
    Board_EnableCaches();
    capstone_mailbox_init(&g_capstone_mailbox);
    Board_StartM4();
    EthernetConsole_Init();
    (void)PortentaEthernet_Start(3000U);
    for (;;) {
        PortentaEthernet_Poll();
        PortentaUsbCdc_Poll();
        EthernetConsole_Poll();
    }
}
