#include "ethernet_console.h"
#include "native_ethernet.h"
#include "usb_cdc.h"
#include "stm32h7xx_hal.h"
#include <string.h>

static char g_command[24];
static uint32_t g_length;

static void write_text(const char *text)
{
    (void)PortentaUsbCdc_Write((const uint8_t *)text, (uint32_t)strlen(text));
}

static void write_u32(uint32_t value)
{
    char digits[10];
    uint32_t n = 0U;
    do { digits[n++] = (char)('0' + value % 10U); value /= 10U; } while (value != 0U);
    while (n != 0U) {
        const uint8_t byte = (uint8_t)digits[--n];
        (void)PortentaUsbCdc_Write(&byte, 1U);
    }
}

static void write_hex32(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    for (uint32_t i = 0U; i < 8U; ++i) {
        const uint8_t byte = (uint8_t)digits[(value >> ((7U - i) * 4U)) & 0x0FU];
        (void)PortentaUsbCdc_Write(&byte, 1U);
    }
}

static void show_status(void)
{
    portenta_eth_info_t eth;
    PortentaEthernet_GetInfo(&eth);
    write_text("STATUS clock_mhz="); write_u32(HAL_RCC_GetSysClockFreq() / 1000000U);
    write_text(" hclk_mhz="); write_u32(HAL_RCC_GetHCLKFreq() / 1000000U);
    write_text(" eth_started="); write_u32(PortentaEthernet_IsStarted());
    write_text(" start_result="); write_u32(PortentaEthernet_GetStartResult());
    write_text(" ready="); write_u32(PortentaEthernet_IsReady());
    write_text(" udp_echo="); write_u32(PortentaEthernet_UdpEchoReady());
    write_text(" phy_addr="); write_u32(eth.phy_address);
    write_text(" phy_id=0x"); write_hex32(eth.phy_id);
    write_text(" bmsr=0x"); write_hex32(eth.phy_bmsr);
    write_text(" scsr=0x"); write_hex32(eth.phy_scsr);
    write_text(" link="); write_u32(eth.link_up);
    write_text(" speed_mbps="); write_u32(eth.speed_mbps);
    write_text(" full_duplex="); write_u32(eth.full_duplex);
    write_text(" ip=");
    write_u32(eth.ipv4 & 0xFFU); write_text(".");
    write_u32((eth.ipv4 >> 8U) & 0xFFU); write_text(".");
    write_u32((eth.ipv4 >> 16U) & 0xFFU); write_text(".");
    write_u32((eth.ipv4 >> 24U) & 0xFFU);
    write_text("\r\n");
}

static void command_done(void)
{
    g_command[g_length] = '\0';
    if (strcmp(g_command, "help") == 0) {
        write_text("Portenta Ethernet diagnostic\r\nhelp | status\r\n");
    } else if (strcmp(g_command, "status") == 0) {
        show_status();
    } else if (g_length != 0U) {
        write_text("ERR command; type help\r\n");
    }
    g_length = 0U;
}

void EthernetConsole_Init(void) { g_length = 0U; }

void EthernetConsole_Poll(void)
{
    uint8_t byte;
    if (PortentaUsbCdc_ReadByte(&byte) == 0U) return;
    if ((byte == '\r') || (byte == '\n')) command_done();
    else if ((byte >= 0x20U) && (byte <= 0x7EU) && (g_length < sizeof(g_command) - 1U))
        g_command[g_length++] = (char)byte;
}
