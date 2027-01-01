#include "usb_console.h"

#include "camera_capture.h"
#include "frame_pipeline.h"
#include "native_ethernet.h"
#include "usb_cdc.h"
#include "stm32h7xx_hal.h"

#include <stddef.h>
#include <string.h>

static char g_command[48];
static uint32_t g_command_length;
static uint32_t g_after_sequence;
static uint8_t g_streaming;
static uint8_t g_clock_ok;

static void write_text(const char *text)
{
    (void)PortentaUsbCdc_Write((const uint8_t *)text, (uint32_t)strlen(text));
}

static void write_u32(uint32_t value)
{
    char digits[10];
    uint32_t length = 0U;
    do {
        digits[length++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);
    while (length != 0U) {
        const uint8_t byte = (uint8_t)digits[--length];
        (void)PortentaUsbCdc_Write(&byte, 1U);
    }
}

static void write_hex16(uint16_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    for (uint32_t i = 0U; i < 4U; ++i) {
        const uint8_t byte = (uint8_t)digits[(value >> ((3U - i) * 4U)) & 0x0FU];
        (void)PortentaUsbCdc_Write(&byte, 1U);
    }
}

static void show_status(void)
{
    frame_pipeline_stats_t camera;
    portenta_eth_info_t ethernet;
    FramePipeline_GetStats(&camera);
    PortentaEthernet_GetInfo(&ethernet);
    write_text("STATUS clock_ok="); write_u32(g_clock_ok);
    write_text(" core_mhz="); write_u32(HAL_RCC_GetSysClockFreq() / 1000000U);
    write_text(" hclk_mhz="); write_u32(HAL_RCC_GetHCLKFreq() / 1000000U);
    write_text(" sensor_id=0x"); write_hex16(camera.sensor_id);
    write_text(" camera_running="); write_u32(camera.running);
    write_text(" frames="); write_u32(camera.frames);
    write_text(" camera_errors="); write_u32(camera.errors);
    write_text(" pipeline_stalls="); write_u32(camera.stalls);
    write_text(" eth_started="); write_u32(PortentaEthernet_IsStarted());
    write_text(" link="); write_u32(ethernet.link_up);
    write_text(" link_mbps="); write_u32(ethernet.speed_mbps);
    write_text(" ip=");
    write_u32(ethernet.ipv4 & 0xFFU); write_text(".");
    write_u32((ethernet.ipv4 >> 8U) & 0xFFU); write_text(".");
    write_u32((ethernet.ipv4 >> 16U) & 0xFFU); write_text(".");
    write_u32((ethernet.ipv4 >> 24U) & 0xFFU);
    write_text(" usb_status="); write_u32(PortentaUsbCdc_GetStatus());
    write_text("\r\n");
}

static uint8_t send_frame(void)
{
    frame_ref_t frame;
    const uint32_t started = HAL_GetTick();
    while (FramePipeline_Acquire(g_after_sequence, &frame) == 0U) {
        uint8_t byte;
        if (PortentaUsbCdc_ReadByte(&byte) != 0U) return 0U;
        FramePipeline_Poll();
        PortentaEthernet_Poll();
        if ((uint32_t)(HAL_GetTick() - started) > 1000U) return 0U;
    }
    g_after_sequence = frame.sequence;
    uint8_t header[20] = {'P', 'C', 'A', 'M'};
    const uint32_t dimensions = ((uint32_t)frame.width << 16U) | frame.height;
    const uint32_t fields[4] = {frame.sequence, dimensions, frame.length, frame.timestamp_ms};
    for (uint32_t field = 0U; field < 4U; ++field) {
        for (uint32_t byte = 0U; byte < 4U; ++byte) {
            header[4U + field * 4U + byte] = (uint8_t)(fields[field] >> (byte * 8U));
        }
    }
    const uint8_t sent =
        (PortentaUsbCdc_WriteBlocking(header, sizeof(header), 500U) != 0U &&
         PortentaUsbCdc_WriteBlocking(frame.pixels, frame.length, 500U) != 0U) ? 1U : 0U;
    FramePipeline_Release(&frame);
    return sent;
}

static void command_done(void)
{
    g_command[g_command_length] = '\0';
    if (strcmp(g_command, "help") == 0) {
        write_text("Portenta H7 camera stream\r\nhelp | status | snap | stream\r\n");
    } else if (strcmp(g_command, "status") == 0) {
        show_status();
    } else if (strcmp(g_command, "snap") == 0) {
        if (send_frame() == 0U) write_text("ERR frame not sent\r\n");
    } else if (strcmp(g_command, "stream") == 0) {
        g_streaming = 1U;
        write_text("PCAM stream; send any byte to stop\r\n");
    } else if (g_command_length != 0U) {
        write_text("ERR unknown command; type help\r\n");
    }
    g_command_length = 0U;
}

void UsbConsole_Init(uint8_t clock_ok)
{
    g_clock_ok = clock_ok;
    g_command_length = 0U;
    g_after_sequence = 0U;
    g_streaming = 0U;
}

void UsbConsole_Poll(void)
{
    uint8_t byte;
    if (g_streaming != 0U) {
        if (send_frame() == 0U) {
            while (PortentaUsbCdc_ReadByte(&byte) != 0U) {
            }
            g_streaming = 0U;
            write_text("\r\nSTREAM stopped\r\n");
        }
        return;
    }
    if (PortentaUsbCdc_ReadByte(&byte) == 0U) return;
    if ((byte == '\r') || (byte == '\n')) {
        command_done();
    } else if ((byte == 0x08U) || (byte == 0x7FU)) {
        if (g_command_length != 0U) --g_command_length;
    } else if ((byte >= 0x20U) && (byte <= 0x7EU) &&
               (g_command_length < (sizeof(g_command) - 1U))) {
        g_command[g_command_length++] = (char)byte;
    }
}
