#ifndef RW007_LWIP_NETIF_H
#define RW007_LWIP_NETIF_H

#include "FreeRTOS.h"
#include "queue.h"
#include "lwip/netif.h"
#include "rw007_dhcp_lifecycle.h"
#include "rw007_lwip_frame.h"
#include "rw007_lwip_link.h"

typedef struct {
    uint16_t length;
    uint8_t packet[RW_PACKET_SIZE];
} RwLwipTxPacket;

typedef struct {
    struct netif netif;
    QueueHandle_t tx_queue;
    RwLwipLinkState link_state;
    RwDhcpLifecycle dhcp_lifecycle;
    uint8_t link_callback_pending;
    uint8_t mac[6];
    RwLwipTxPacket tx_scratch;
    uint8_t tx_frame_scratch[RW_STA_ETH_MAX_FRAME_SIZE];
    uint8_t rx_frame_scratch[RW_STA_ETH_MAX_FRAME_SIZE];
} RwLwipNetif;

err_t RwLwipNetif_LinkOutput(struct netif *netif, struct pbuf *p);
err_t RwLwipNetif_Create(RwLwipNetif *adapter, const uint8_t mac[6]);
err_t RwLwipNetif_Add(RwLwipNetif *adapter);
err_t RwLwipNetif_SetConnected(RwLwipNetif *adapter, uint8_t connected);
uint8_t RwLwipNetif_IsConnected(RwLwipNetif *adapter);
void RwLwipNetif_GetDhcpStatus(RwLwipNetif *adapter,
                               RwDhcpLifecycle *status);
BaseType_t RwLwipNetif_TxDequeue(RwLwipNetif *adapter,
                                 RwLwipTxPacket *packet,
                                 TickType_t wait_ticks);
err_t RwLwipNetif_Input(RwLwipNetif *adapter, const uint8_t *packet,
                        size_t packet_length);

#endif
