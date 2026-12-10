#include "rw007_dhcp_lifecycle.h"

#include <stddef.h>

static void clear_lease(RwDhcpLifecycle *lifecycle)
{
    lifecycle->ipv4 = 0U;
    lifecycle->netmask = 0U;
    lifecycle->gateway = 0U;
}

void RwDhcpLifecycle_Init(RwDhcpLifecycle *lifecycle)
{
    if (lifecycle == NULL) return;
    lifecycle->state = RW_DHCP_STATE_OFF;
    lifecycle->deadline_ms = 0U;
    clear_lease(lifecycle);
    lifecycle->error = 0;
    lifecycle->retry_count = 0U;
    lifecycle->retry_pending = 0U;
}

uint8_t RwDhcpLifecycle_CanStart(const RwDhcpLifecycle *lifecycle,
                                 uint8_t wifi_associated,
                                 uint8_t lwip_link_applied)
{
    if (lifecycle == NULL || wifi_associated == 0U ||
        lwip_link_applied == 0U)
        return 0U;
    return (uint8_t)(lifecycle->state == RW_DHCP_STATE_OFF ||
                     lifecycle->state == RW_DHCP_STATE_DISCONNECTED);
}

uint8_t RwDhcpLifecycle_CanRetry(const RwDhcpLifecycle *lifecycle,
                                 uint8_t wifi_associated,
                                 uint8_t lwip_link_applied)
{
    if (lifecycle == NULL || wifi_associated == 0U ||
        lwip_link_applied == 0U || lifecycle->retry_pending != 0U)
        return 0U;
    return (uint8_t)(lifecycle->state == RW_DHCP_STATE_TIMED_OUT ||
                     lifecycle->state == RW_DHCP_STATE_START_FAILED);
}

uint32_t RwDhcpLifecycle_ScheduleRetry(RwDhcpLifecycle *lifecycle,
                                      uint32_t now_ms)
{
    uint32_t delay_ms;
    if (lifecycle == NULL || lifecycle->retry_pending != 0U ||
        (lifecycle->state != RW_DHCP_STATE_TIMED_OUT &&
         lifecycle->state != RW_DHCP_STATE_START_FAILED))
        return 0U;

    if (lifecycle->retry_count < 5U)
    {
        delay_ms = 1000U << lifecycle->retry_count;
        ++lifecycle->retry_count;
    }
    else
    {
        delay_ms = 30000U;
        lifecycle->retry_count = 6U;
    }
    lifecycle->deadline_ms = now_ms + delay_ms;
    lifecycle->retry_pending = 1U;
    return delay_ms;
}

void RwDhcpLifecycle_RetryFired(RwDhcpLifecycle *lifecycle)
{
    if (lifecycle != NULL) lifecycle->retry_pending = 0U;
}

void RwDhcpLifecycle_Begin(RwDhcpLifecycle *lifecycle, uint32_t now_ms,
                           uint32_t timeout_ms)
{
    if (lifecycle == NULL) return;
    lifecycle->state = RW_DHCP_STATE_ACQUIRING;
    lifecycle->deadline_ms = now_ms + timeout_ms;
    clear_lease(lifecycle);
    lifecycle->error = 0;
    lifecycle->retry_pending = 0U;
}

void RwDhcpLifecycle_SetBound(RwDhcpLifecycle *lifecycle, uint32_t ipv4,
                              uint32_t netmask, uint32_t gateway)
{
    if (lifecycle == NULL) return;
    lifecycle->state = RW_DHCP_STATE_BOUND;
    lifecycle->deadline_ms = 0U;
    lifecycle->ipv4 = ipv4;
    lifecycle->netmask = netmask;
    lifecycle->gateway = gateway;
    lifecycle->error = 0;
    lifecycle->retry_count = 0U;
    lifecycle->retry_pending = 0U;
}

uint8_t RwDhcpLifecycle_AddressLost(RwDhcpLifecycle *lifecycle,
                                    uint32_t now_ms, uint32_t timeout_ms)
{
    if (lifecycle == NULL) return 0U;
    clear_lease(lifecycle);
    if (lifecycle->state != RW_DHCP_STATE_BOUND) return 0U;
    lifecycle->state = RW_DHCP_STATE_REACQUIRING;
    lifecycle->deadline_ms = now_ms + timeout_ms;
    lifecycle->error = 0;
    return 1U;
}

uint8_t RwDhcpLifecycle_TimeoutExpired(const RwDhcpLifecycle *lifecycle,
                                       uint32_t now_ms)
{
    if (lifecycle == NULL ||
        (lifecycle->state != RW_DHCP_STATE_ACQUIRING &&
         lifecycle->state != RW_DHCP_STATE_REACQUIRING))
        return 0U;
    return (uint8_t)((int32_t)(now_ms - lifecycle->deadline_ms) >= 0);
}

uint8_t RwDhcpLifecycle_MarkTimedOut(RwDhcpLifecycle *lifecycle,
                                     uint32_t now_ms)
{
    if (RwDhcpLifecycle_TimeoutExpired(lifecycle, now_ms) == 0U) return 0U;
    lifecycle->state = RW_DHCP_STATE_TIMED_OUT;
    lifecycle->deadline_ms = 0U;
    clear_lease(lifecycle);
    lifecycle->error = 0;
    return 1U;
}

void RwDhcpLifecycle_MarkStartFailed(RwDhcpLifecycle *lifecycle,
                                     int32_t error)
{
    if (lifecycle == NULL) return;
    lifecycle->state = RW_DHCP_STATE_START_FAILED;
    lifecycle->deadline_ms = 0U;
    clear_lease(lifecycle);
    lifecycle->error = error;
}

void RwDhcpLifecycle_Disconnect(RwDhcpLifecycle *lifecycle)
{
    if (lifecycle == NULL) return;
    lifecycle->state = RW_DHCP_STATE_DISCONNECTED;
    lifecycle->deadline_ms = 0U;
    clear_lease(lifecycle);
    lifecycle->error = 0;
    lifecycle->retry_count = 0U;
    lifecycle->retry_pending = 0U;
}

const char *RwDhcpStateName(RwDhcpState state)
{
    switch (state) {
    case RW_DHCP_STATE_OFF: return "OFF";
    case RW_DHCP_STATE_ACQUIRING: return "ACQUIRING";
    case RW_DHCP_STATE_BOUND: return "BOUND";
    case RW_DHCP_STATE_REACQUIRING: return "REACQUIRING";
    case RW_DHCP_STATE_TIMED_OUT: return "TIMED_OUT";
    case RW_DHCP_STATE_START_FAILED: return "START_FAILED";
    case RW_DHCP_STATE_DISCONNECTED: return "DISCONNECTED";
    default: return "INVALID";
    }
}
