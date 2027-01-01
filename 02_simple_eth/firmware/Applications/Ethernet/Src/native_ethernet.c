#include "native_ethernet.h"

#include "stm32h7xx_hal.h"
#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/icmp.h"
#include "lwip/init.h"
#include "lwip/inet_chksum.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/raw.h"
#include "lwip/timeouts.h"
#include "lwip/udp.h"
#include "netif/ethernet.h"

#include <string.h>

#define ETH_RX_BUFFER_SIZE 1536U   /* >= 1518 max frame, multiple of 32 */
#define ETH_RX_POOL_COUNT 16U
#define ETH_MAX_TX_SEGMENTS 8U
#define ETH_PHY_BMSR 1U
#define ETH_PHY_ID1 2U
#define ETH_PHY_ID2 3U
#define ETH_PHY_LINK_STATUS (1U << 2U)
#define PING_TARGET_ID 0x4857U
#define PING_DATA_SIZE 16U
#define ETH_PHY_BCR 0U
#define ETH_PHY_SCSR 31U          /* LAN8742A special control/status */
#define ETH_PHY_SCSR_SPEED_MASK (7U << 2U)
#define ETH_PHY_SCSR_100FD (6U << 2U)
#define ETH_PHY_SCSR_100HD (2U << 2U)
#define ETH_PHY_SCSR_10FD (5U << 2U)
#define ETH_LINK_POLL_MS 250U

static ETH_HandleTypeDef g_eth;
static ETH_DMADescTypeDef g_tx_descriptors[ETH_TX_DESC_CNT] __attribute__((section(".eth_dma"), aligned(32)));
static ETH_DMADescTypeDef g_rx_descriptors[ETH_RX_DESC_CNT] __attribute__((section(".eth_dma"), aligned(32)));
static uint8_t g_rx_buffers[ETH_RX_POOL_COUNT][ETH_RX_BUFFER_SIZE] __attribute__((section(".eth_dma"), aligned(32)));
static uint8_t g_rx_buffer_used[ETH_RX_POOL_COUNT];
static uint8_t g_mac_address[6] = {0x02U, 0x48U, 0x37U, 0x00U, 0x00U, 0x01U};
static struct netif g_netif;
static struct raw_pcb *g_ping_pcb;
static struct udp_pcb *g_udp_echo_pcb;
static uint16_t g_ping_sequence;
static uint32_t g_ping_started;
static uint32_t g_ping_rtt;
static uint8_t g_ping_complete;
static uint8_t g_started;
static uint8_t g_start_result = 0xFFU;
static uint8_t g_link_up;
static uint8_t g_mac_running;
static uint8_t g_dhcp_running;
static uint8_t g_using_static;
static uint32_t g_phy_address;
static uint32_t g_phy_scsr;
static uint32_t g_link_checked_at;
static uint32_t g_dhcp_started_at;
static uint32_t g_dhcp_timeout_ms;
static uint32_t g_rx_packets;
static uint32_t g_tx_packets;
static uint32_t g_tx_errors;
static uint32_t g_rx_drops;
static uint64_t g_tx_cycles;
static uint32_t g_tx_max_cycles;
uint32_t g_eth_sub_max_cycles[3];   /* 0 PHY poll, 1 RX+lwIP input, 2 timers */
#define SUB_MAX(i, t0) do { const uint32_t d_ = DWT->CYCCNT - (t0); if (d_ > g_eth_sub_max_cycles[i]) g_eth_sub_max_cycles[i] = d_; } while (0)

u32_t sys_now(void)
{
    return HAL_GetTick();
}

static void udp_echo_receive(void *argument, struct udp_pcb *pcb,
                             struct pbuf *packet, const ip_addr_t *source,
                             u16_t source_port)
{
    (void)argument;
    if (packet == NULL) return;
    (void)udp_sendto(pcb, packet, source, source_port);
    pbuf_free(packet);
}

/* Portenta Ethernet bring-up, ported from Arduino's mbed
 * TARGET_PORTENTA_H7/stm32h7_eth_init.c (decoded from libmbed.a):
 * the LAN8742A samples its configuration straps on the rising edge of nRST.
 *   RXD0/MODE0 (PC4) = 1, RXD1/MODE1 (PC5) = 1 -> MODE[2:0]=111, autoneg all
 *   nINT/REFCLKO (PA1) = 1                     -> nINTSEL=1: PHY drives the
 *                                                 50 MHz RMII REF_CLK
 * Without this the PHY may never output REF_CLK and HAL_ETH_Init() times out
 * in the MAC DMA software reset. */
void HAL_ETH_MspInit(ETH_HandleTypeDef *heth)
{
    (void)heth;
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    __HAL_RCC_GPIOJ_CLK_ENABLE();
    __HAL_RCC_ETH1MAC_CLK_ENABLE();
    __HAL_RCC_ETH1TX_CLK_ENABLE();
    __HAL_RCC_ETH1RX_CLK_ENABLE();

    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Pin = GPIO_PIN_15;                         /* PJ15: PHY nRST */
    HAL_GPIO_Init(GPIOJ, &gpio);
    gpio.Pin = GPIO_PIN_4 | GPIO_PIN_5;             /* MODE0/MODE1 straps */
    HAL_GPIO_Init(GPIOC, &gpio);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4 | GPIO_PIN_5, GPIO_PIN_SET);
    gpio.Pin = GPIO_PIN_1;                          /* nINTSEL strap */
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
    HAL_Delay(25U);
    HAL_GPIO_WritePin(GPIOJ, GPIO_PIN_15, GPIO_PIN_RESET);
    HAL_Delay(100U);
    HAL_GPIO_WritePin(GPIOJ, GPIO_PIN_15, GPIO_PIN_SET);   /* straps latch */

    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF11_ETH;
    /* PG11 TX_EN, PG12 TXD1, PG13 TXD0 (Portenta PinNames.h). PG14 was wrong
     * and corrupted every transmitted frame's second data bit. */
    gpio.Pin = GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13;
    HAL_GPIO_Init(GPIOG, &gpio);
    gpio.Pin = GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5;   /* MDC, RXD0, RXD1 */
    HAL_GPIO_Init(GPIOC, &gpio);
    gpio.Pin = GPIO_PIN_1 | GPIO_PIN_2;                /* REF_CLK, MDIO */
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pull = GPIO_PULLUP;
    gpio.Pin = GPIO_PIN_7;                             /* CRS_DV */
    HAL_GPIO_Init(GPIOA, &gpio);
}

static int rx_buffer_index(const uint8_t *buffer)
{
    for (uint32_t i = 0U; i < ETH_RX_POOL_COUNT; ++i) {
        if (buffer == g_rx_buffers[i]) return (int)i;
    }
    return -1;
}

void HAL_ETH_RxAllocateCallback(uint8_t **buffer)
{
    *buffer = NULL;
    for (uint32_t i = 0U; i < ETH_RX_POOL_COUNT; ++i) {
        if (g_rx_buffer_used[i] == 0U) {
            g_rx_buffer_used[i] = 1U;
            *buffer = g_rx_buffers[i];
            break;
        }
    }
}

void HAL_ETH_RxLinkCallback(void **start, void **end, uint8_t *buffer, uint16_t length)
{
    struct pbuf *segment = pbuf_alloc(PBUF_RAW, length, PBUF_POOL);
    const int index = rx_buffer_index(buffer);
    if ((segment != NULL) && (pbuf_take(segment, buffer, length) == ERR_OK)) {
        if (*start == NULL) {
            *start = segment;
            *end = segment;
        } else {
            pbuf_cat((struct pbuf *)*end, segment);
            *end = segment;
        }
    } else {
        ++g_rx_drops;
        if (segment != NULL) pbuf_free(segment);
    }
    if (index >= 0) g_rx_buffer_used[(uint32_t)index] = 0U;
}

/* Transmit is blocking and lwIP frees the pbuf after linkoutput returns, so
 * the HAL release step has nothing to free. */
void HAL_ETH_TxFreeCallback(uint32_t *buffer)
{
    (void)buffer;
}

static err_t native_eth_linkoutput(struct netif *netif, struct pbuf *packet)
{
    (void)netif;
    ETH_BufferTypeDef buffers[ETH_MAX_TX_SEGMENTS];
    uint32_t segment_count = 0U;
    struct pbuf *segment = packet;
    while ((segment != NULL) && (segment_count < ETH_MAX_TX_SEGMENTS)) {
        buffers[segment_count].buffer = (uint8_t *)segment->payload;
        buffers[segment_count].len = segment->len;
        ++segment_count;
        segment = segment->next;
    }
    if ((segment != NULL) || (segment_count == 0U)) return ERR_BUF;
    for (uint32_t i = 0U; i < segment_count; ++i) {
        buffers[i].next = ((i + 1U) < segment_count) ? &buffers[i + 1U] : NULL;
    }
    /* TX pbufs live in cacheable AXI SRAM: write dirty lines back to RAM
     * before the ETH DMA reads them (32-byte line granularity). */
    for (uint32_t i = 0U; i < segment_count; ++i) {
        const uintptr_t start = (uintptr_t)buffers[i].buffer & ~(uintptr_t)31U;
        const uintptr_t end = (uintptr_t)buffers[i].buffer + buffers[i].len;
        SCB_CleanDCache_by_Addr((uint32_t *)start, (int32_t)(end - start));
    }
    ETH_TxPacketConfigTypeDef config = {0};
    config.Attributes = ETH_TX_PACKETS_FEATURES_CRCPAD;
    config.Length = packet->tot_len;
    config.TxBuffer = &buffers[0];
    /* pData must be non-NULL: HAL_ETH_ReleaseTxPacket() only retires (and
     * decrements BuffersInUse for) descriptors with a packet address. With
     * NULL, BuffersInUse grew forever and the release loop became O(packets
     * ever sent): throughput fell from 20 to 5 Mbit/s within 20 s. */
    config.pData = packet;
    /* ...but only HAL_ETH_Transmit_IT copies pData into CurrentPacketAddress;
     * the blocking HAL_ETH_Transmit does not, so set it here. */
    g_eth.TxDescList.CurrentPacketAddress = (uint32_t *)packet;
    config.CRCPadCtrl = ETH_CRC_PAD_INSERT;
    const uint32_t tx_start = DWT->CYCCNT;
    const HAL_StatusTypeDef status = HAL_ETH_Transmit(&g_eth, &config, 100U);
    const uint32_t tx_cycles = DWT->CYCCNT - tx_start;
    g_tx_cycles += tx_cycles;
    if (tx_cycles > g_tx_max_cycles) g_tx_max_cycles = tx_cycles;
    (void)HAL_ETH_ReleaseTxPacket(&g_eth);
    if (status == HAL_OK) {
        ++g_tx_packets;
        return ERR_OK;
    }
    ++g_tx_errors;
    return ERR_IF;
}

static err_t native_eth_netif_init(struct netif *netif)
{
    netif->name[0] = 'e';
    netif->name[1] = 'n';
    netif->hwaddr_len = 6U;
    memcpy(netif->hwaddr, g_mac_address, sizeof(g_mac_address));
    netif->mtu = 1500U;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;
    netif->output = etharp_output;
    netif->linkoutput = native_eth_linkoutput;
    return ERR_OK;
}

static int phy_find(uint32_t *address)
{
    for (uint32_t phy = 0U; phy < 32U; ++phy) {
        uint32_t id1 = 0U;
        uint32_t id2 = 0U;
        if ((HAL_ETH_ReadPHYRegister(&g_eth, phy, ETH_PHY_ID1, &id1) == HAL_OK) &&
            (HAL_ETH_ReadPHYRegister(&g_eth, phy, ETH_PHY_ID2, &id2) == HAL_OK) &&
            ((id1 != 0U) && (id1 != 0xFFFFU)) && ((id2 != 0U) && (id2 != 0xFFFFU))) {
            *address = phy;
            return 1;
        }
    }
    return 0;
}

static void use_static_address(void)
{
    ip4_addr_t address;
    ip4_addr_t mask;
    ip4_addr_t gateway;
    IP4_ADDR(&address, PORTENTA_ETH_STATIC_IP0, PORTENTA_ETH_STATIC_IP1,
             PORTENTA_ETH_STATIC_IP2, PORTENTA_ETH_STATIC_IP3);
    IP4_ADDR(&mask, 255U, 255U, 255U, 0U);
    IP4_ADDR(&gateway, PORTENTA_ETH_STATIC_IP0, PORTENTA_ETH_STATIC_IP1,
             PORTENTA_ETH_STATIC_IP2, 1U);
    netif_set_addr(&g_netif, &address, &mask, &gateway);
    g_using_static = 1U;
}

/* Match the MAC to what the PHY negotiated (the HAL default is 100M/full,
 * which silently breaks a 10 Mb/s or half-duplex link). */
static void link_came_up(void)
{
    ETH_MACConfigTypeDef mac;
    (void)HAL_ETH_ReadPHYRegister(&g_eth, g_phy_address, ETH_PHY_SCSR, &g_phy_scsr);
    const uint32_t mode = g_phy_scsr & ETH_PHY_SCSR_SPEED_MASK;
    (void)HAL_ETH_GetMACConfig(&g_eth, &mac);
    mac.Speed = ((mode == ETH_PHY_SCSR_100FD) || (mode == ETH_PHY_SCSR_100HD))
        ? ETH_SPEED_100M : ETH_SPEED_10M;
    mac.DuplexMode = ((mode == ETH_PHY_SCSR_100FD) || (mode == ETH_PHY_SCSR_10FD))
        ? ETH_FULLDUPLEX_MODE : ETH_HALFDUPLEX_MODE;
    (void)HAL_ETH_SetMACConfig(&g_eth, &mac);
    if (HAL_ETH_Start(&g_eth) == HAL_OK) g_mac_running = 1U;
    netif_set_link_up(&g_netif);
    g_using_static = 0U;
    if (g_dhcp_timeout_ms == 0U) {
        use_static_address();
    } else if (dhcp_start(&g_netif) == ERR_OK) {
        g_dhcp_running = 1U;
        g_dhcp_started_at = HAL_GetTick();
    } else {
        use_static_address();
    }
    g_link_up = 1U;
}

static void link_went_down(void)
{
    if (g_dhcp_running != 0U) {
        dhcp_stop(&g_netif);
        g_dhcp_running = 0U;
    }
    netif_set_link_down(&g_netif);
    if (g_mac_running != 0U) {
        (void)HAL_ETH_Stop(&g_eth);
        g_mac_running = 0U;
    }
    g_link_up = 0U;
}

static void native_eth_poll(void)
{
    const uint32_t now = HAL_GetTick();
    uint32_t t0 = DWT->CYCCNT;
    if ((uint32_t)(now - g_link_checked_at) >= ETH_LINK_POLL_MS) {
        g_link_checked_at = now;
        uint32_t bmsr = 0U;
        /* BMSR link bit latches low; the second read gives current state. */
        (void)HAL_ETH_ReadPHYRegister(&g_eth, g_phy_address, ETH_PHY_BMSR, &bmsr);
        (void)HAL_ETH_ReadPHYRegister(&g_eth, g_phy_address, ETH_PHY_BMSR, &bmsr);
        const uint8_t link = ((bmsr & ETH_PHY_LINK_STATUS) != 0U) ? 1U : 0U;
        if ((link != 0U) && (g_link_up == 0U)) link_came_up();
        else if ((link == 0U) && (g_link_up != 0U)) link_went_down();
    }
    if ((g_dhcp_running != 0U) && (dhcp_supplied_address(&g_netif) == 0U) &&
        ((uint32_t)(now - g_dhcp_started_at) >= g_dhcp_timeout_ms)) {
        /* No DHCP server (typical for a direct laptop cable): fall back. */
        dhcp_stop(&g_netif);
        g_dhcp_running = 0U;
        use_static_address();
    }
    SUB_MAX(0U, t0);
    t0 = DWT->CYCCNT;
    if (g_mac_running != 0U) {
        for (uint32_t budget = 0U; budget < 16U; ++budget) {
            void *received = NULL;
            if ((HAL_ETH_ReadData(&g_eth, &received) != HAL_OK) || (received == NULL)) break;
            ++g_rx_packets;
            struct pbuf *packet = (struct pbuf *)received;
            if (g_netif.input(packet, &g_netif) != ERR_OK) pbuf_free(packet);
        }
    }
    SUB_MAX(1U, t0);
    t0 = DWT->CYCCNT;
    sys_check_timeouts();
    SUB_MAX(2U, t0);
}

portenta_eth_result_t PortentaEthernet_Start(uint32_t dhcp_timeout_ms)
{
    if (g_started != 0U) return PORTENTA_ETH_OK;
    memset(g_rx_buffer_used, 0, sizeof(g_rx_buffer_used));
    memset(&g_eth, 0, sizeof(g_eth));
    /* D2 SRAM holds the DMA descriptors and RX buffers. */
    RCC->AHB2ENR |= RCC_AHB2ENR_D2SRAM1EN | RCC_AHB2ENR_D2SRAM2EN | RCC_AHB2ENR_D2SRAM3EN;
    (void)RCC->AHB2ENR;
    /* Locally administered MAC derived from the 96-bit unique device ID. */
    const uint32_t uid = *(volatile const uint32_t *)UID_BASE ^
                         *(volatile const uint32_t *)(UID_BASE + 4U) ^
                         *(volatile const uint32_t *)(UID_BASE + 8U);
    g_mac_address[3] = (uint8_t)(uid >> 16U);
    g_mac_address[4] = (uint8_t)(uid >> 8U);
    g_mac_address[5] = (uint8_t)uid;
    g_eth.Instance = ETH;
    g_eth.Init.MACAddr = g_mac_address;
    g_eth.Init.MediaInterface = HAL_ETH_RMII_MODE;
    g_eth.Init.TxDesc = g_tx_descriptors;
    g_eth.Init.RxDesc = g_rx_descriptors;
    g_eth.Init.RxBuffLen = ETH_RX_BUFFER_SIZE;
    if (HAL_ETH_Init(&g_eth) != HAL_OK) {
        g_start_result = PORTENTA_ETH_MAC_ERROR;
        return g_start_result;
    }
    HAL_ETH_SetMDIOClockRange(&g_eth);
    if (phy_find(&g_phy_address) == 0) {
        (void)HAL_ETH_DeInit(&g_eth);
        g_start_result = PORTENTA_ETH_PHY_ERROR;
        return g_start_result;
    }
    g_dhcp_timeout_ms = dhcp_timeout_ms;
    lwip_init();
    ip4_addr_t any_address;
    ip4_addr_set_zero(&any_address);
    if (netif_add(&g_netif, &any_address, &any_address, &any_address, NULL,
                  native_eth_netif_init, ethernet_input) == NULL) {
        if (g_udp_echo_pcb != NULL) udp_remove(g_udp_echo_pcb);
        g_udp_echo_pcb = NULL;
        (void)HAL_ETH_DeInit(&g_eth);
        return PORTENTA_ETH_MAC_ERROR;
    }
    netif_set_default(&g_netif);
    netif_set_up(&g_netif);
    /* Keep UDP registration after the reference Ethernet/LwIP startup. */
    g_udp_echo_pcb = udp_new_ip_type(IPADDR_TYPE_V4);
    if ((g_udp_echo_pcb == NULL) ||
        (udp_bind(g_udp_echo_pcb, IP4_ADDR_ANY, PORTENTA_ETH_UDP_ECHO_PORT) != ERR_OK)) {
        if (g_udp_echo_pcb != NULL) udp_remove(g_udp_echo_pcb);
        g_udp_echo_pcb = NULL;
    } else {
        udp_recv(g_udp_echo_pcb, udp_echo_receive, NULL);
    }
    g_started = 1U;
    g_start_result = PORTENTA_ETH_OK;
    g_link_checked_at = HAL_GetTick() - ETH_LINK_POLL_MS;
    native_eth_poll();
    return PORTENTA_ETH_OK;
}

void PortentaEthernet_Poll(void)
{
    if (g_started != 0U) native_eth_poll();
}

uint8_t PortentaEthernet_IsReady(void)
{
    return ((g_started != 0U) && (g_link_up != 0U) &&
            !ip4_addr_isany_val(*netif_ip4_addr(&g_netif))) ? 1U : 0U;
}

void PortentaEthernet_GetInfo(portenta_eth_info_t *info)
{
    if (info == NULL) return;
    memset(info, 0, sizeof(*info));
    if (g_started == 0U) return;
    info->ipv4 = ip4_addr_get_u32(netif_ip4_addr(&g_netif));
    info->netmask = ip4_addr_get_u32(netif_ip4_netmask(&g_netif));
    info->gateway = ip4_addr_get_u32(netif_ip4_gw(&g_netif));
    info->round_trip_ms = g_ping_rtt;
    info->link_up = g_link_up;
    info->speed_mbps = ((g_phy_scsr & (1U << 3U)) != 0U) ? 100U : 10U;
    info->full_duplex = ((g_phy_scsr & (1U << 4U)) != 0U) ? 1U : 0U;
    info->static_fallback = g_using_static;
    info->rx_packets = g_rx_packets;
    info->tx_packets = g_tx_packets;
    info->tx_errors = g_tx_errors;
    info->rx_drops = g_rx_drops;
    {
        const uint32_t mhz = HAL_RCC_GetSysClockFreq() / 1000000U;
        info->tx_avg_us = (g_tx_packets != 0U) ? (uint32_t)(g_tx_cycles / g_tx_packets / mhz) : 0U;
        info->tx_max_us = g_tx_max_cycles / mhz;
    }
    memcpy(info->mac, g_mac_address, sizeof(info->mac));
    uint32_t id1 = 0U;
    uint32_t id2 = 0U;
    info->phy_address = g_phy_address;
    (void)HAL_ETH_ReadPHYRegister(&g_eth, g_phy_address, ETH_PHY_ID1, &id1);
    (void)HAL_ETH_ReadPHYRegister(&g_eth, g_phy_address, ETH_PHY_ID2, &id2);
    (void)HAL_ETH_ReadPHYRegister(&g_eth, g_phy_address, ETH_PHY_BCR, &info->phy_bmcr);
    (void)HAL_ETH_ReadPHYRegister(&g_eth, g_phy_address, ETH_PHY_BMSR, &info->phy_bmsr);
    (void)HAL_ETH_ReadPHYRegister(&g_eth, g_phy_address, ETH_PHY_SCSR, &info->phy_scsr);
    info->phy_id = (id1 << 16U) | id2;
}

uint8_t PortentaEthernet_IsStarted(void) { return g_started; }
uint8_t PortentaEthernet_UdpEchoReady(void)
{
    return (g_started != 0U && g_udp_echo_pcb != NULL) ? 1U : 0U;
}

uint32_t PortentaEthernet_RxBuffersFree(void)
{
    uint32_t free_count = 0U;
    for (uint32_t i = 0U; i < ETH_RX_POOL_COUNT; ++i) free_count += (g_rx_buffer_used[i] == 0U) ? 1U : 0U;
    return free_count;
}

uint32_t PortentaEthernet_DmaStatus(void) { return ETH->DMACSR; }
uint32_t PortentaEthernet_TxBuffersInUse(void) { return g_eth.TxDescList.BuffersInUse; }

void PortentaEthernet_RestartAutoneg(void)
{
    /* BMCR bit 9 restart autonegotiation, bit 12 autoneg enable. The link
     * drops and returns; Poll() re-applies speed/duplex on link up. */
    if (g_started != 0U) {
        (void)HAL_ETH_WritePHYRegister(&g_eth, g_phy_address, ETH_PHY_BCR, (1U << 12U) | (1U << 9U));
    }
}
uint8_t PortentaEthernet_GetStartResult(void) { return g_start_result; }

static u8_t ping_receive(void *argument, struct raw_pcb *pcb, struct pbuf *packet,
                         const ip_addr_t *source)
{
    (void)argument;
    (void)pcb;
    (void)source;
    struct icmp_echo_hdr echo;
    if ((packet->tot_len >= sizeof(echo)) &&
        (pbuf_copy_partial(packet, &echo, sizeof(echo), 0U) == sizeof(echo)) &&
        (ICMPH_TYPE(&echo) == ICMP_ER) &&
        (lwip_ntohs(echo.id) == PING_TARGET_ID) &&
        (lwip_ntohs(echo.seqno) == g_ping_sequence)) {
        g_ping_rtt = HAL_GetTick() - g_ping_started;
        g_ping_complete = 1U;
        return 1U;
    }
    return 0U;
}

static err_t ping_start(void)
{
    ip_addr_t destination;
    IP_ADDR4(&destination, 1U, 1U, 1U, 1U);
    g_ping_pcb = raw_new(IP_PROTO_ICMP);
    if (g_ping_pcb == NULL) return ERR_MEM;
    raw_recv(g_ping_pcb, ping_receive, NULL);
    raw_bind_netif(g_ping_pcb, &g_netif);
    struct pbuf *packet = pbuf_alloc(PBUF_IP, (u16_t)(sizeof(struct icmp_echo_hdr) + PING_DATA_SIZE), PBUF_RAM);
    if (packet == NULL) {
        raw_remove(g_ping_pcb);
        g_ping_pcb = NULL;
        return ERR_MEM;
    }
    struct icmp_echo_hdr *echo = (struct icmp_echo_hdr *)packet->payload;
    ICMPH_TYPE_SET(echo, ICMP_ECHO);
    ICMPH_CODE_SET(echo, 0U);
    echo->id = lwip_htons(PING_TARGET_ID);
    echo->seqno = lwip_htons(++g_ping_sequence);
    memset((uint8_t *)echo + sizeof(*echo), 0xA5, PING_DATA_SIZE);
    echo->chksum = 0U;
    echo->chksum = inet_chksum(echo, packet->len);
    g_ping_started = HAL_GetTick();
    g_ping_complete = 0U;
    const err_t result = raw_sendto(g_ping_pcb, packet, &destination);
    pbuf_free(packet);
    if (result != ERR_OK) {
        raw_remove(g_ping_pcb);
        g_ping_pcb = NULL;
    }
    return result;
}

portenta_eth_result_t PortentaEthernet_DhcpPing(portenta_eth_info_t *info,
                                                uint32_t dhcp_timeout_ms,
                                                uint32_t ping_timeout_ms)
{
    if (info == NULL) return PORTENTA_ETH_MAC_ERROR;
    const portenta_eth_result_t started = PortentaEthernet_Start(dhcp_timeout_ms);
    if (started != PORTENTA_ETH_OK) return started;
    const uint32_t wait_start = HAL_GetTick();
    while ((PortentaEthernet_IsReady() == 0U) &&
           ((uint32_t)(HAL_GetTick() - wait_start) < (dhcp_timeout_ms + 3000U))) {
        native_eth_poll();
    }
    PortentaEthernet_GetInfo(info);
    if (g_link_up == 0U) return PORTENTA_ETH_PHY_ERROR;
    if (PortentaEthernet_IsReady() == 0U) return PORTENTA_ETH_DHCP_TIMEOUT;
    if (ping_start() != ERR_OK) return PORTENTA_ETH_PING_TIMEOUT;
    const uint32_t ping_start_tick = HAL_GetTick();
    while ((g_ping_complete == 0U) &&
           ((uint32_t)(HAL_GetTick() - ping_start_tick) < ping_timeout_ms)) {
        native_eth_poll();
    }
    if (g_ping_pcb != NULL) {
        raw_remove(g_ping_pcb);
        g_ping_pcb = NULL;
    }
    PortentaEthernet_GetInfo(info);
    return (g_ping_complete != 0U) ? PORTENTA_ETH_OK : PORTENTA_ETH_PING_TIMEOUT;
}
