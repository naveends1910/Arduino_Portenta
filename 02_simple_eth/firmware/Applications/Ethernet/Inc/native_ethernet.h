#ifndef PORTENTA_NATIVE_ETHERNET_H
#define PORTENTA_NATIVE_ETHERNET_H

#include <stdint.h>

typedef enum {
    PORTENTA_ETH_OK = 0,
    PORTENTA_ETH_PHY_ERROR,
    PORTENTA_ETH_MAC_ERROR,
    PORTENTA_ETH_DHCP_TIMEOUT,
    PORTENTA_ETH_PING_TIMEOUT
} portenta_eth_result_t;

typedef struct {
    uint32_t ipv4;
    uint32_t netmask;
    uint32_t gateway;
    uint32_t round_trip_ms;
    uint32_t rx_packets;
    uint32_t tx_packets;
    uint32_t tx_errors;
    uint32_t rx_drops;
    uint32_t tx_avg_us;    
    uint32_t tx_max_us;
    uint16_t speed_mbps;
    uint8_t link_up;
    uint8_t full_duplex;
    uint8_t static_fallback;
    uint8_t mac[6];
    uint32_t phy_address;
    uint32_t phy_id;
    uint32_t phy_bmcr;
    uint32_t phy_bmsr;
    uint32_t phy_scsr;
} portenta_eth_info_t;

 

#define PORTENTA_ETH_STATIC_IP0 192U
#define PORTENTA_ETH_STATIC_IP1 168U
#define PORTENTA_ETH_STATIC_IP2 1U
#define PORTENTA_ETH_STATIC_IP3 100U

#define PORTENTA_ETH_UDP_ECHO_PORT 5005U

 


portenta_eth_result_t PortentaEthernet_Start(uint32_t dhcp_timeout_ms);
void PortentaEthernet_Poll(void);
uint8_t PortentaEthernet_IsReady(void);
uint8_t PortentaEthernet_IsStarted(void);
 
uint8_t PortentaEthernet_GetStartResult(void);
uint32_t PortentaEthernet_RxBuffersFree(void);
uint32_t PortentaEthernet_DmaStatus(void);
 
uint32_t PortentaEthernet_TxBuffersInUse(void);
void PortentaEthernet_RestartAutoneg(void);
void PortentaEthernet_GetInfo(portenta_eth_info_t *info);
uint8_t PortentaEthernet_UdpEchoReady(void);

portenta_eth_result_t PortentaEthernet_DhcpPing(portenta_eth_info_t *info,
                                                uint32_t dhcp_timeout_ms,
                                                uint32_t ping_timeout_ms);

#endif
