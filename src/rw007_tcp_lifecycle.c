#include "rw007_tcp_lifecycle.h"

#include <stddef.h>
#include <string.h>

#define RW_TCP_CONNECT_TIMEOUT_MS 10000U
#define RW_TCP_SEND_TIMEOUT_MS 5000U
#define RW_TCP_RECEIVE_TIMEOUT_MS 10000U
#define RW_TCP_CLOSE_TIMEOUT_MS 5000U
#define RW_TCP_OVERALL_TIMEOUT_MS 30000U

static uint32_t phase_timeout_ms(RwTcpState state)
{
    switch (state) {
    case RW_TCP_STATE_CONNECTING:
        return RW_TCP_CONNECT_TIMEOUT_MS;
    case RW_TCP_STATE_SENDING:
        return RW_TCP_SEND_TIMEOUT_MS;
    case RW_TCP_STATE_RECEIVING:
        return RW_TCP_RECEIVE_TIMEOUT_MS;
    case RW_TCP_STATE_CLOSING:
        return RW_TCP_CLOSE_TIMEOUT_MS;
    default:
        return 0U;
    }
}

static RwTcpFailure phase_timeout_failure(RwTcpState state)
{
    switch (state) {
    case RW_TCP_STATE_CONNECTING:
        return RW_TCP_FAILURE_CONNECT_TIMEOUT;
    case RW_TCP_STATE_SENDING:
        return RW_TCP_FAILURE_SEND_TIMEOUT;
    case RW_TCP_STATE_RECEIVING:
        return RW_TCP_FAILURE_RECEIVE_TIMEOUT;
    case RW_TCP_STATE_CLOSING:
        return RW_TCP_FAILURE_CLOSE_TIMEOUT;
    default:
        return RW_TCP_FAILURE_OVERALL_TIMEOUT;
    }
}

static void advance_if_complete(RwTcpLifecycle *lifecycle, uint32_t now_ms)
{
    if (lifecycle->tx_bytes != lifecycle->expected_bytes) return;

    if (lifecycle->rx_bytes == lifecycle->expected_bytes) {
        lifecycle->state = RW_TCP_STATE_CLOSING;
        lifecycle->phase_started_ms = now_ms;
    } else {
        lifecycle->state = RW_TCP_STATE_RECEIVING;
        lifecycle->phase_started_ms = now_ms;
    }
}

uint8_t RwTcpLifecycle_CanStart(uint8_t wifi_associated,
                                uint8_t lwip_link_up,
                                uint8_t dhcp_bound)
{
    return (uint8_t)(wifi_associated != 0U && lwip_link_up != 0U &&
                     dhcp_bound != 0U);
}

void RwTcpLifecycle_Init(RwTcpLifecycle *lifecycle)
{
    if (lifecycle == NULL) return;
    memset(lifecycle, 0, sizeof(*lifecycle));
}

uint8_t RwTcpLifecycle_Begin(RwTcpLifecycle *lifecycle, uint32_t now_ms,
                             uint32_t expected_bytes)
{
    if (lifecycle == NULL || expected_bytes == 0U ||
        lifecycle->state != RW_TCP_STATE_IDLE)
        return 0U;

    lifecycle->state = RW_TCP_STATE_CONNECTING;
    lifecycle->failure = RW_TCP_FAILURE_NONE;
    lifecycle->error = 0;
    lifecycle->started_ms = now_ms;
    lifecycle->phase_started_ms = now_ms;
    lifecycle->expected_bytes = expected_bytes;
    lifecycle->tx_bytes = 0U;
    lifecycle->rx_bytes = 0U;
    lifecycle->pcb_owned = 0U;
    lifecycle->peer_closed = 0U;
    return 1U;
}

void RwTcpLifecycle_SetPcbOwned(RwTcpLifecycle *lifecycle, uint8_t owned)
{
    if (lifecycle == NULL) return;
    lifecycle->pcb_owned = owned != 0U ? 1U : 0U;
}

uint8_t RwTcpLifecycle_Connected(RwTcpLifecycle *lifecycle, uint32_t now_ms)
{
    if (lifecycle == NULL ||
        lifecycle->state != RW_TCP_STATE_CONNECTING)
        return 0U;

    lifecycle->state = RW_TCP_STATE_SENDING;
    lifecycle->phase_started_ms = now_ms;
    return 1U;
}

uint8_t RwTcpLifecycle_AddTxAcked(RwTcpLifecycle *lifecycle,
                                  uint32_t now_ms, uint32_t bytes)
{
    if (lifecycle == NULL || lifecycle->state != RW_TCP_STATE_SENDING ||
        bytes == 0U || bytes > lifecycle->expected_bytes - lifecycle->tx_bytes)
        return 0U;

    lifecycle->tx_bytes += bytes;
    advance_if_complete(lifecycle, now_ms);
    return 1U;
}

uint8_t RwTcpLifecycle_AddRxBytes(RwTcpLifecycle *lifecycle,
                                  uint32_t now_ms, uint32_t bytes)
{
    if (lifecycle == NULL ||
        (lifecycle->state != RW_TCP_STATE_SENDING &&
         lifecycle->state != RW_TCP_STATE_RECEIVING) ||
        bytes == 0U || bytes > lifecycle->expected_bytes - lifecycle->rx_bytes)
        return 0U;

    lifecycle->rx_bytes += bytes;
    advance_if_complete(lifecycle, now_ms);
    return 1U;
}

uint8_t RwTcpLifecycle_PeerClosed(RwTcpLifecycle *lifecycle)
{
    if (lifecycle == NULL || lifecycle->state != RW_TCP_STATE_CLOSING)
        return 0U;
    lifecycle->peer_closed = 1U;
    return 1U;
}

uint8_t RwTcpLifecycle_CloseQueued(RwTcpLifecycle *lifecycle)
{
    if (lifecycle == NULL || lifecycle->state != RW_TCP_STATE_CLOSING ||
        lifecycle->peer_closed == 0U)
        return 0U;

    lifecycle->state = RW_TCP_STATE_COMPLETE;
    lifecycle->pcb_owned = 0U;
    return 1U;
}

void RwTcpLifecycle_Fail(RwTcpLifecycle *lifecycle, RwTcpFailure failure,
                         int32_t error)
{
    if (lifecycle == NULL ||
        lifecycle->state == RW_TCP_STATE_COMPLETE ||
        lifecycle->state == RW_TCP_STATE_FAILED)
        return;

    lifecycle->state = RW_TCP_STATE_FAILED;
    lifecycle->failure = failure;
    lifecycle->error = error;
    lifecycle->pcb_owned = 0U;
}

uint8_t RwTcpLifecycle_CheckTimeout(RwTcpLifecycle *lifecycle,
                                    uint32_t now_ms)
{
    uint32_t phase_timeout;
    if (lifecycle == NULL ||
        lifecycle->state == RW_TCP_STATE_IDLE ||
        lifecycle->state == RW_TCP_STATE_COMPLETE ||
        lifecycle->state == RW_TCP_STATE_FAILED)
        return 0U;

    if ((uint32_t)(now_ms - lifecycle->started_ms) >=
        RW_TCP_OVERALL_TIMEOUT_MS) {
        RwTcpLifecycle_Fail(lifecycle, RW_TCP_FAILURE_OVERALL_TIMEOUT, 0);
        return 1U;
    }

    phase_timeout = phase_timeout_ms(lifecycle->state);
    if (phase_timeout != 0U &&
        (uint32_t)(now_ms - lifecycle->phase_started_ms) >= phase_timeout) {
        RwTcpLifecycle_Fail(lifecycle,
                            phase_timeout_failure(lifecycle->state), 0);
        return 1U;
    }
    return 0U;
}

const char *RwTcpStateName(RwTcpState state)
{
    switch (state) {
    case RW_TCP_STATE_IDLE: return "IDLE";
    case RW_TCP_STATE_CONNECTING: return "CONNECTING";
    case RW_TCP_STATE_SENDING: return "SENDING";
    case RW_TCP_STATE_RECEIVING: return "RECEIVING";
    case RW_TCP_STATE_CLOSING: return "CLOSING";
    case RW_TCP_STATE_COMPLETE: return "COMPLETE";
    case RW_TCP_STATE_FAILED: return "FAILED";
    default: return "INVALID";
    }
}

const char *RwTcpFailureName(RwTcpFailure failure)
{
    switch (failure) {
    case RW_TCP_FAILURE_NONE: return "NONE";
    case RW_TCP_FAILURE_CONFIG: return "CONFIG";
    case RW_TCP_FAILURE_RESOURCE: return "RESOURCE";
    case RW_TCP_FAILURE_CONNECT_TIMEOUT: return "CONNECT_TIMEOUT";
    case RW_TCP_FAILURE_SEND_TIMEOUT: return "SEND_TIMEOUT";
    case RW_TCP_FAILURE_RECEIVE_TIMEOUT: return "RECEIVE_TIMEOUT";
    case RW_TCP_FAILURE_CLOSE_TIMEOUT: return "CLOSE_TIMEOUT";
    case RW_TCP_FAILURE_OVERALL_TIMEOUT: return "OVERALL_TIMEOUT";
    case RW_TCP_FAILURE_CONNECT: return "CONNECT";
    case RW_TCP_FAILURE_SEND: return "SEND";
    case RW_TCP_FAILURE_RECEIVE: return "RECEIVE";
    case RW_TCP_FAILURE_CLOSE: return "CLOSE";
    case RW_TCP_FAILURE_DISCONNECTED: return "DISCONNECTED";
    case RW_TCP_FAILURE_BAD_RESPONSE: return "BAD_RESPONSE";
    default: return "INVALID";
    }
}
