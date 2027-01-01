#ifndef PORTENTA_LWIPOPTS_H
#define PORTENTA_LWIPOPTS_H

#define NO_SYS                          1
#define SYS_LIGHTWEIGHT_PROT            0
#define LWIP_SOCKET                     0
#define LWIP_NETCONN                    0
#define LWIP_NETIF_API                  0
#define LWIP_TIMERS                     1
#define LWIP_IPV4                       1
#define LWIP_IPV6                       0
#define LWIP_ARP                        1
#define LWIP_ETHERNET                   1
#define LWIP_DHCP                       1
#define LWIP_ICMP                       1
#define LWIP_RAW                        1
#define LWIP_UDP                        1
#define LWIP_TCP                        1
#define LWIP_DNS                        0
#define LWIP_IGMP                       0
#define LWIP_NETIF_LINK_CALLBACK        1
#define LWIP_NETIF_STATUS_CALLBACK      1
#define LWIP_NETIF_TX_SINGLE_PBUF        1
#define LWIP_CHECKSUM_CTRL_PER_NETIF    0
#define ETH_PAD_SIZE                    0
#define MEM_ALIGNMENT                   8
#define MEM_SIZE                        (160 * 1024)
#define MEMP_NUM_PBUF                   32
#define PBUF_POOL_SIZE                  24
#define PBUF_POOL_BUFSIZE               1600
#define MEMP_NUM_SYS_TIMEOUT            16
#define MEMP_NUM_RAW_PCB                4
#define MEMP_NUM_UDP_PCB                6
#define MEMP_NUM_TCP_PCB                8
#define MEMP_NUM_TCP_SEG                160
#define MEMP_NUM_ARP_QUEUE              4
#define ARP_TABLE_SIZE                  10
#define DHCP_DOES_ARP_CHECK             0
 

#define TCP_MSS                         1460
#define TCP_SND_BUF                     (32 * TCP_MSS)
#define TCP_SND_QUEUELEN                (4 * TCP_SND_BUF / TCP_MSS)
#define TCP_WND                         (4 * TCP_MSS)
#define MEMP_NUM_TCP_PCB_LISTEN         2
#define LWIP_STATS                      0
#define LWIP_DEBUG                      0
#define LWIP_PROVIDE_ERRNO              1

#endif
