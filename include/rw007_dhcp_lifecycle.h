#ifndef RW007_DHCP_LIFECYCLE_H
#define RW007_DHCP_LIFECYCLE_H

#include <stdint.h>

typedef enum {
    RW_DHCP_STATE_OFF = 0,
    RW_DHCP_STATE_ACQUIRING,
    RW_DHCP_STATE_BOUND,
    RW_DHCP_STATE_REACQUIRING,
    RW_DHCP_STATE_TIMED_OUT,
    RW_DHCP_STATE_START_FAILED,
    RW_DHCP_STATE_DISCONNECTED
} RwDhcpState;

typedef struct {
    RwDhcpState state;
    uint32_t deadline_ms;
    uint32_t ipv4;
    uint32_t netmask;
    uint32_t gateway;
    int32_t error;
    uint8_t retry_count;
    uint8_t retry_pending;
} RwDhcpLifecycle;

void RwDhcpLifecycle_Init(RwDhcpLifecycle *lifecycle);
uint8_t RwDhcpLifecycle_CanStart(const RwDhcpLifecycle *lifecycle,
                                 uint8_t wifi_associated,
                                 uint8_t lwip_link_applied);
uint8_t RwDhcpLifecycle_CanRetry(const RwDhcpLifecycle *lifecycle,
                                 uint8_t wifi_associated,
                                 uint8_t lwip_link_applied);
uint32_t RwDhcpLifecycle_ScheduleRetry(RwDhcpLifecycle *lifecycle,
                                      uint32_t now_ms);
void RwDhcpLifecycle_RetryFired(RwDhcpLifecycle *lifecycle);
void RwDhcpLifecycle_Begin(RwDhcpLifecycle *lifecycle, uint32_t now_ms,
                           uint32_t timeout_ms);
void RwDhcpLifecycle_SetBound(RwDhcpLifecycle *lifecycle, uint32_t ipv4,
                              uint32_t netmask, uint32_t gateway);
uint8_t RwDhcpLifecycle_AddressLost(RwDhcpLifecycle *lifecycle,
                                    uint32_t now_ms, uint32_t timeout_ms);
uint8_t RwDhcpLifecycle_TimeoutExpired(const RwDhcpLifecycle *lifecycle,
                                       uint32_t now_ms);
uint8_t RwDhcpLifecycle_MarkTimedOut(RwDhcpLifecycle *lifecycle,
                                     uint32_t now_ms);
void RwDhcpLifecycle_MarkStartFailed(RwDhcpLifecycle *lifecycle,
                                     int32_t error);
void RwDhcpLifecycle_Disconnect(RwDhcpLifecycle *lifecycle);
const char *RwDhcpStateName(RwDhcpState state);

#endif
