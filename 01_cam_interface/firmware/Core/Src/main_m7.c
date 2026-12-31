#include "platform_m7.h"
#include "shared_mailbox.h"
#include "camera_capture.h"
#include "stm32h7xx_hal.h"

static uint8_t g_frame[PORTENTA_CAMERA_BYTES]
    __attribute__((section(".frame_dma"), aligned(32), used));
volatile uint32_t g_camera_frame_checksum;
volatile uint32_t g_camera_capture_status;
volatile uint32_t g_camera_capture_count;

static void delay_half_second(void)
{
    const uint32_t start = DWT->CYCCNT;
    const uint32_t half_second = SystemCoreClock / 2U;
    while ((uint32_t)(DWT->CYCCNT - start) < half_second) {
        __NOP();
    }
}

void SysTick_Handler(void)
{
    HAL_IncTick();
}

int main(void)
{
    __disable_irq();
    PlatformM7_Init();
    /* Set HAL's tick scale from the bootloader's live RCC tree. */
    SystemCoreClockUpdate();
    HAL_Init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    __enable_irq();
    capstone_mailbox_init(&g_capstone_mailbox);
    PlatformM7_StartM4();

    g_camera_capture_status = (uint32_t)PortentaCamera_Init();
    if (g_camera_capture_status != PORTENTA_CAMERA_OK) {
        for (;;) {
            PlatformM7_ToggleBlue();
            HAL_Delay(200U);
        }
    }

    g_camera_capture_status = (uint32_t)PortentaCamera_CaptureQvga(g_frame, sizeof(g_frame), 3000U);
    if (g_camera_capture_status != PORTENTA_CAMERA_OK) {
        for (;;) {
            PlatformM7_ToggleBlue();
            HAL_Delay(200U);
        }
    }
    g_camera_capture_count = PortentaCamera_GetFrameCount();

    uint32_t checksum = 2166136261U;
    for (uint32_t i = 0U; i < sizeof(g_frame); ++i) {
        checksum = (checksum ^ g_frame[i]) * 16777619U;
    }
    g_camera_frame_checksum = checksum;

    /* Blue is the capture result indicator: a 500 ms DWT interval gives a
     * one-second full heartbeat cycle. Camera errors use a faster blink. */
    PlatformM7_ToggleBlue();
    for (;;) {
        delay_half_second();
        PlatformM7_ToggleBlue();
    }
}
