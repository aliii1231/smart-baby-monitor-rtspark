#include "rw007_lwip_netif.h"

#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/ip4_addr.h"
#include "lwip/pbuf.h"
#include "lwip/timeouts.h"
#include "lwip/tcpip.h"
#include "usart1_log.h"
#include <string.h>

#if defined(RW007_TCP_TEST_ENABLE) && RW007_TCP_TEST_ENABLE
#include "rw007_tcp_test.h"
#endif

#define RW007_DHCP_ACQUIRE_TIMEOUT_MS 30000U

static void rw007_netif_status_changed(struct netif *netif);
static void rw007_dhcp_acquire_timeout(void *arg);
static void rw007_dhcp_retry(void *arg);
static void clear_ipv4_addresses(struct netif *netif);

static void schedule_dhcp_retry(RwLwipNetif *adapter)
{
    uint32_t delay_ms;
    taskENTER_CRITICAL();
    delay_ms = RwDhcpLifecycle_ScheduleRetry(
        &adapter->dhcp_lifecycle, sys_now());
    taskEXIT_CRITICAL();
    if (delay_ms == 0U) return;
    sys_untimeout(rw007_dhcp_retry, adapter);
    sys_timeout(delay_ms, rw007_dhcp_retry, adapter);
    USART1_Log("DHCP retry backoff_ms=%lu\r\n",
               (unsigned long)delay_ms);
}

static void start_dhcp_retry_timer(RwLwipNetif *adapter)
{
    err_t status = dhcp_start(&adapter->netif);
    if (status == ERR_OK)
    {
        taskENTER_CRITICAL();
        RwDhcpLifecycle_Begin(&adapter->dhcp_lifecycle, sys_now(),
                              RW007_DHCP_ACQUIRE_TIMEOUT_MS);
        taskEXIT_CRITICAL();
        sys_untimeout(rw007_dhcp_acquire_timeout, adapter);
        sys_timeout(RW007_DHCP_ACQUIRE_TIMEOUT_MS,
                    rw007_dhcp_acquire_timeout, adapter);
        return;
    }

    USART1_Log("DHCP start failed err=%d\r\n", (int)status);
    dhcp_release_and_stop(&adapter->netif);
    clear_ipv4_addresses(&adapter->netif);
    taskENTER_CRITICAL();
    RwDhcpLifecycle_MarkStartFailed(&adapter->dhcp_lifecycle,
                                    (int32_t)status);
    taskEXIT_CRITICAL();
    schedule_dhcp_retry(adapter);
}

static void clear_ipv4_addresses(struct netif *netif)
{
    ip4_addr_t zero;
    ip4_addr_set_zero(&zero);
    netif_set_addr(netif, &zero, &zero, &zero);
}

static void record_dhcp_bound(RwLwipNetif *adapter, struct netif *netif)
{
    taskENTER_CRITICAL();
    RwDhcpLifecycle_SetBound(
        &adapter->dhcp_lifecycle,
        ip4_addr_get_u32(netif_ip4_addr(netif)),
        ip4_addr_get_u32(netif_ip4_netmask(netif)),
        ip4_addr_get_u32(netif_ip4_gw(netif)));
    taskEXIT_CRITICAL();
}

static void rw007_netif_status_changed(struct netif *netif)
{
    RwLwipNetif *adapter = (RwLwipNetif *)netif->state;
    uint8_t requested;
    uint8_t rearm_timeout = 0U;

    if (adapter == NULL) return;
    taskENTER_CRITICAL();
    requested = RwLwipLinkState_Requested(&adapter->link_state);
    taskEXIT_CRITICAL();

    if (requested == 0U || !netif_is_link_up(netif)) {
        sys_untimeout(rw007_dhcp_acquire_timeout, adapter);
        sys_untimeout(rw007_dhcp_retry, adapter);
        taskENTER_CRITICAL();
        RwDhcpLifecycle_Disconnect(&adapter->dhcp_lifecycle);
        taskEXIT_CRITICAL();
        return;
    }

    if (dhcp_supplied_address(netif) != 0U) {
        sys_untimeout(rw007_dhcp_acquire_timeout, adapter);
        sys_untimeout(rw007_dhcp_retry, adapter);
        record_dhcp_bound(adapter, netif);
        return;
    }

    taskENTER_CRITICAL();
    rearm_timeout = RwDhcpLifecycle_AddressLost(
        &adapter->dhcp_lifecycle, sys_now(),
        RW007_DHCP_ACQUIRE_TIMEOUT_MS);
    taskEXIT_CRITICAL();
    if (rearm_timeout != 0U)
        sys_timeout(RW007_DHCP_ACQUIRE_TIMEOUT_MS,
                    rw007_dhcp_acquire_timeout, adapter);
}

static void rw007_dhcp_acquire_timeout(void *arg)
{
    RwLwipNetif *adapter = (RwLwipNetif *)arg;
    uint8_t requested;
    uint8_t expired;
    if (adapter == NULL) return;

    taskENTER_CRITICAL();
    requested = RwLwipLinkState_Requested(&adapter->link_state);
    taskEXIT_CRITICAL();
    if (requested == 0U || !netif_is_link_up(&adapter->netif)) {
        sys_untimeout(rw007_dhcp_retry, adapter);
        taskENTER_CRITICAL();
        RwDhcpLifecycle_Disconnect(&adapter->dhcp_lifecycle);
        taskEXIT_CRITICAL();
        return;
    }

    if (dhcp_supplied_address(&adapter->netif) != 0U) {
        record_dhcp_bound(adapter, &adapter->netif);
        return;
    }

    taskENTER_CRITICAL();
    expired = RwDhcpLifecycle_MarkTimedOut(&adapter->dhcp_lifecycle,
                                            sys_now());
    taskEXIT_CRITICAL();
    if (expired == 0U) return;

    dhcp_release_and_stop(&adapter->netif);
    clear_ipv4_addresses(&adapter->netif);
    schedule_dhcp_retry(adapter);
}

static void rw007_dhcp_retry(void *arg)
{
    RwLwipNetif *adapter = (RwLwipNetif *)arg;
    uint8_t requested;
    if (adapter == NULL) return;

    taskENTER_CRITICAL();
    RwDhcpLifecycle_RetryFired(&adapter->dhcp_lifecycle);
    taskEXIT_CRITICAL();
    taskENTER_CRITICAL();
    requested = RwLwipLinkState_Requested(&adapter->link_state);
    taskEXIT_CRITICAL();
    if (requested == 0U || !netif_is_up(&adapter->netif) ||
        !netif_is_link_up(&adapter->netif))
    {
        taskENTER_CRITICAL();
        RwDhcpLifecycle_Disconnect(&adapter->dhcp_lifecycle);
        taskEXIT_CRITICAL();
        return;
    }

    taskENTER_CRITICAL();
    uint8_t can_retry = RwDhcpLifecycle_CanRetry(
        &adapter->dhcp_lifecycle, requested,
        (uint8_t)(netif_is_up(&adapter->netif) &&
                  netif_is_link_up(&adapter->netif)));
    taskEXIT_CRITICAL();
    if (can_retry == 0U) return;

    if (dhcp_supplied_address(&adapter->netif) != 0U) {
        record_dhcp_bound(adapter, &adapter->netif);
        return;
    }
    start_dhcp_retry_timer(adapter);
}

static err_t rw007_netif_init(struct netif *netif)
{
    RwLwipNetif *adapter = (RwLwipNetif *)netif->state;
    if (adapter == NULL) return ERR_ARG;
    netif->name[0] = 'r';
    netif->name[1] = 'w';
    netif->hwaddr_len = sizeof(adapter->mac);
    memcpy(netif->hwaddr, adapter->mac, sizeof(adapter->mac));
    netif->mtu = 1500U;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;
    netif->output = etharp_output;
    netif->linkoutput = RwLwipNetif_LinkOutput;
    netif_set_status_callback(netif, rw007_netif_status_changed);
    return ERR_OK;
}

err_t RwLwipNetif_LinkOutput(struct netif *netif, struct pbuf *p)
{
    RwLwipNetif *adapter;
    size_t frame_length;
    size_t packet_length = 0U;
    RwStatus status;
    RwLwipTxPacket *message;
    BaseType_t tx_queued;

    if (netif == NULL || p == NULL) return ERR_ARG;
    adapter = (RwLwipNetif *)netif->state;
    if (adapter == NULL || adapter->tx_queue == NULL) return ERR_IF;
    taskENTER_CRITICAL();
    const uint8_t connected = RwLwipLinkState_Requested(&adapter->link_state);
    taskEXIT_CRITICAL();
    if (connected == 0U) return ERR_IF;
    if (p->tot_len < RW_STA_ETH_MIN_FRAME_SIZE ||
        p->tot_len > RW_STA_ETH_MAX_FRAME_SIZE)
        return ERR_BUF;

    frame_length = p->tot_len;
    if (pbuf_copy_partial(p, adapter->tx_frame_scratch, (u16_t)frame_length,
                          0U) != frame_length)
        return ERR_BUF;

    message = &adapter->tx_scratch;
    status = RwLwipFrame_EncodeTx(RW_WIFI_STATE_CONNECTED,
                                  adapter->tx_frame_scratch, frame_length,
                                  message->packet, sizeof(message->packet),
                                  &packet_length);
    if (status != RW_OK) return ERR_BUF;
    message->length = (uint16_t)packet_length;
    tx_queued = xQueueSend(adapter->tx_queue, message, 0U);
#if defined(RW007_TCP_TEST_ENABLE) && RW007_TCP_TEST_ENABLE
    RwTcpTest_DiagLinkOutput(tx_queued == pdTRUE ? ERR_OK : ERR_MEM);
#endif
    if (tx_queued != pdTRUE)
        return ERR_MEM;
    return ERR_OK;
}

err_t RwLwipNetif_Create(RwLwipNetif *adapter, const uint8_t mac[6])
{
    if (adapter == NULL || Rw_IsValidUnicastMac(mac) == 0U) return ERR_ARG;
    memset(adapter, 0, sizeof(*adapter));
    memcpy(adapter->mac, mac, sizeof(adapter->mac));
    RwDhcpLifecycle_Init(&adapter->dhcp_lifecycle);
    adapter->tx_queue = xQueueCreate(1U, sizeof(RwLwipTxPacket));
    if (adapter->tx_queue == NULL) return ERR_MEM;
    return ERR_OK;
}

err_t RwLwipNetif_Add(RwLwipNetif *adapter)
{
    if (adapter == NULL || adapter->tx_queue == NULL) return ERR_ARG;
    ip4_addr_t ipaddr;
    ip4_addr_t netmask;
    ip4_addr_t gateway;
    ip4_addr_set_zero(&ipaddr);
    ip4_addr_set_zero(&netmask);
    ip4_addr_set_zero(&gateway);
    if (netif_add(&adapter->netif, &ipaddr, &netmask, &gateway, adapter,
                  rw007_netif_init, tcpip_input) == NULL)
        return ERR_IF;
    netif_set_down(&adapter->netif);
    netif_set_link_down(&adapter->netif);
    return ERR_OK;
}

static void rw007_netif_update_link(void *arg)
{
    RwLwipNetif *adapter = (RwLwipNetif *)arg;
    uint8_t connected;
    taskENTER_CRITICAL();
    adapter->link_callback_pending = 0U;
    connected = RwLwipLinkState_Requested(&adapter->link_state);
    taskEXIT_CRITICAL();

    if (connected != 0U) {
        netif_set_up(&adapter->netif);
        netif_set_link_up(&adapter->netif);
        taskENTER_CRITICAL();
        RwLwipLinkState_SetApplied(&adapter->link_state, 1U);
        taskEXIT_CRITICAL();

        taskENTER_CRITICAL();
        uint8_t can_start = RwDhcpLifecycle_CanStart(
            &adapter->dhcp_lifecycle, connected,
            (uint8_t)(netif_is_up(&adapter->netif) &&
                      netif_is_link_up(&adapter->netif)));
        taskEXIT_CRITICAL();
        if (can_start != 0U) {
            start_dhcp_retry_timer(adapter);
        }
        return;
    }

    sys_untimeout(rw007_dhcp_acquire_timeout, adapter);
    sys_untimeout(rw007_dhcp_retry, adapter);
    taskENTER_CRITICAL();
    RwDhcpLifecycle_Disconnect(&adapter->dhcp_lifecycle);
    taskEXIT_CRITICAL();
    dhcp_release_and_stop(&adapter->netif);
    clear_ipv4_addresses(&adapter->netif);
    netif_set_link_down(&adapter->netif);
    netif_set_down(&adapter->netif);
    taskENTER_CRITICAL();
    RwLwipLinkState_SetApplied(&adapter->link_state, 0U);
    taskEXIT_CRITICAL();
}

err_t RwLwipNetif_SetConnected(RwLwipNetif *adapter, uint8_t connected)
{
    if (adapter == NULL) return ERR_ARG;
    uint8_t previous_requested;
    taskENTER_CRITICAL();
    previous_requested =
        RwLwipLinkState_Requested(&adapter->link_state);
    RwLwipLinkState_Request(&adapter->link_state, connected);
    if (adapter->netif.input == NULL) {
        RwLwipLinkState_SetApplied(
            &adapter->link_state,
            RwLwipLinkState_Requested(&adapter->link_state));
        taskEXIT_CRITICAL();
        return ERR_OK;
    }
    if (adapter->link_callback_pending != 0U) {
        taskEXIT_CRITICAL();
        return ERR_OK;
    }
    adapter->link_callback_pending = 1U;
    taskEXIT_CRITICAL();

    err_t result = tcpip_callback(rw007_netif_update_link, adapter);
    if (result != ERR_OK) {
        taskENTER_CRITICAL();
        adapter->link_callback_pending = 0U;
        if (connected != 0U &&
            RwLwipLinkState_Requested(&adapter->link_state) == 1U)
            RwLwipLinkState_Request(&adapter->link_state,
                                    previous_requested);
        taskEXIT_CRITICAL();
    }
    return result;
}

uint8_t RwLwipNetif_IsConnected(RwLwipNetif *adapter)
{
    uint8_t connected;
    if (adapter == NULL) return 0U;
    taskENTER_CRITICAL();
    connected = RwLwipLinkState_Applied(&adapter->link_state);
    taskEXIT_CRITICAL();
    return connected;
}

void RwLwipNetif_GetDhcpStatus(RwLwipNetif *adapter,
                               RwDhcpLifecycle *status)
{
    if (adapter == NULL || status == NULL) return;
    taskENTER_CRITICAL();
    *status = adapter->dhcp_lifecycle;
    taskEXIT_CRITICAL();
}

BaseType_t RwLwipNetif_TxDequeue(RwLwipNetif *adapter,
                                 RwLwipTxPacket *packet,
                                 TickType_t wait_ticks)
{
    if (adapter == NULL || adapter->tx_queue == NULL || packet == NULL)
        return pdFALSE;
    return xQueueReceive(adapter->tx_queue, packet, wait_ticks);
}

err_t RwLwipNetif_Input(RwLwipNetif *adapter, const uint8_t *packet,
                        size_t packet_length)
{
    size_t frame_length = 0U;
    RwStatus status;
    struct pbuf *p;
    err_t input_result;
#if defined(RW007_TCP_TEST_ENABLE) && RW007_TCP_TEST_ENABLE
    RwTcpTest_DiagLwipInputCall();
#endif
    if (adapter == NULL || packet == NULL) return ERR_ARG;
    taskENTER_CRITICAL();
    const uint8_t connected = RwLwipLinkState_Requested(&adapter->link_state);
    taskEXIT_CRITICAL();
    if (connected == 0U) return ERR_IF;

    status = RwLwipFrame_DecodeRx(RW_WIFI_STATE_CONNECTED, packet,
                                  packet_length, adapter->rx_frame_scratch,
                                  sizeof(adapter->rx_frame_scratch),
                                  &frame_length);
    if (status != RW_OK) return ERR_BUF;
    if (adapter->netif.input == NULL) return ERR_IF;
    p = pbuf_alloc(PBUF_RAW, (u16_t)frame_length, PBUF_POOL);
    if (p == NULL) return ERR_MEM;
    if (pbuf_take(p, adapter->rx_frame_scratch, (u16_t)frame_length) != ERR_OK) {
        pbuf_free(p);
        return ERR_BUF;
    }
    input_result = adapter->netif.input(p, &adapter->netif);
    if (input_result != ERR_OK) pbuf_free(p);
    return input_result;
}
