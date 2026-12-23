#ifndef LWIPOPTS_H
#define LWIPOPTS_H

#define NO_SYS                          0
#define SYS_LIGHTWEIGHT_PROT            1

#define LWIP_IPV4                       1
#define LWIP_IPV6                       0
#define LWIP_ARP                        1
#define LWIP_ETHERNET                   1
#define LWIP_ICMP                       1
#define LWIP_UDP                        1
#define LWIP_DHCP                       1
#ifndef LWIP_TCP
#define LWIP_TCP                        0
#endif
#define LWIP_DNS                        0
#define LWIP_RAW                        0
#define LWIP_NETCONN                    0
#define LWIP_SOCKET                     0
#define LWIP_AUTOIP                     0
#define LWIP_IGMP                       0
#define LWIP_MDNS_RESPONDER             0
#define LWIP_SNMP                       0

#define LWIP_TIMERS                     1
#define IP_REASSEMBLY                   0
#define IP_FRAG                         0
#define LWIP_COMPAT_MUTEX               1
#define LWIP_TCPIP_CORE_LOCKING         0
#define LWIP_TCPIP_CORE_LOCKING_INPUT   0
#define LWIP_NETIF_API                  0
#define LWIP_NETIF_LOOPBACK             0
#define LWIP_NETIF_HOSTNAME             0
#define LWIP_NETIF_STATUS_CALLBACK      1
#define LWIP_NETIF_LINK_CALLBACK        0
#define LWIP_CHECKSUM_CTRL_PER_NETIF    0
#define LWIP_STATS                      0
#define LWIP_STATS_DISPLAY              0

#define MEM_ALIGNMENT                   4
#define MEM_SIZE                        (8U * 1024U)
#define MEMP_MEM_MALLOC                 0
#define MEM_LIBC_MALLOC                 0
#define MEM_USE_POOLS                   0
#define MEMP_NUM_PBUF                   8
#define PBUF_POOL_SIZE                  8
#define PBUF_POOL_BUFSIZE               512
#define MEMP_NUM_SYS_TIMEOUT            8
#define MEMP_NUM_TCPIP_MSG_INPKT        4
#define TCPIP_MBOX_SIZE                 8
#define TCPIP_THREAD_NAME               "tcpip"
#define TCPIP_THREAD_STACKSIZE          2048
#define TCPIP_THREAD_PRIO               2

#define LWIP_FREERTOS_THREAD_STACKSIZE_IS_STACKWORDS 0
#define LWIP_FREERTOS_MAX_MBOX_SIZE     8
#define LWIP_FREERTOS_MAX_MBOX_COUNT    1
#define LWIP_FREERTOS_MAX_SEM_COUNT     1
#define LWIP_FREERTOS_MAX_THREAD_COUNT  1
#define LWIP_FREERTOS_MAX_STACK_BYTES   4096

#endif
