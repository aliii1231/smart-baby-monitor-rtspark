#ifndef RW007_TCP_LIFECYCLE_H
#define RW007_TCP_LIFECYCLE_H

#include <stdint.h>

typedef enum {
    RW_TCP_STATE_IDLE = 0,
    RW_TCP_STATE_CONNECTING,
    RW_TCP_STATE_SENDING,
    RW_TCP_STATE_RECEIVING,
    RW_TCP_STATE_CLOSING,
    RW_TCP_STATE_COMPLETE,
    RW_TCP_STATE_FAILED
} RwTcpState;

typedef enum {
    RW_TCP_FAILURE_NONE = 0,
    RW_TCP_FAILURE_CONFIG,
    RW_TCP_FAILURE_RESOURCE,
    RW_TCP_FAILURE_CONNECT_TIMEOUT,
    RW_TCP_FAILURE_SEND_TIMEOUT,
    RW_TCP_FAILURE_RECEIVE_TIMEOUT,
    RW_TCP_FAILURE_CLOSE_TIMEOUT,
    RW_TCP_FAILURE_OVERALL_TIMEOUT,
    RW_TCP_FAILURE_CONNECT,
    RW_TCP_FAILURE_SEND,
    RW_TCP_FAILURE_RECEIVE,
    RW_TCP_FAILURE_CLOSE,
    RW_TCP_FAILURE_DISCONNECTED,
    RW_TCP_FAILURE_BAD_RESPONSE
} RwTcpFailure;

typedef struct {
    RwTcpState state;
    RwTcpFailure failure;
    int32_t error;
    uint32_t started_ms;
    uint32_t phase_started_ms;
    uint32_t expected_bytes;
    uint32_t tx_bytes;
    uint32_t rx_bytes;
    uint8_t pcb_owned;
    uint8_t peer_closed;
} RwTcpLifecycle;

uint8_t RwTcpLifecycle_CanStart(uint8_t wifi_associated,
                                uint8_t lwip_link_up,
                                uint8_t dhcp_bound);
void RwTcpLifecycle_Init(RwTcpLifecycle *lifecycle);
uint8_t RwTcpLifecycle_Begin(RwTcpLifecycle *lifecycle, uint32_t now_ms,
                             uint32_t expected_bytes);
void RwTcpLifecycle_SetPcbOwned(RwTcpLifecycle *lifecycle, uint8_t owned);
uint8_t RwTcpLifecycle_Connected(RwTcpLifecycle *lifecycle, uint32_t now_ms);
uint8_t RwTcpLifecycle_AddTxAcked(RwTcpLifecycle *lifecycle,
                                  uint32_t now_ms, uint32_t bytes);
uint8_t RwTcpLifecycle_AddRxBytes(RwTcpLifecycle *lifecycle,
                                  uint32_t now_ms, uint32_t bytes);
uint8_t RwTcpLifecycle_PeerClosed(RwTcpLifecycle *lifecycle);
uint8_t RwTcpLifecycle_CloseQueued(RwTcpLifecycle *lifecycle);
void RwTcpLifecycle_Fail(RwTcpLifecycle *lifecycle, RwTcpFailure failure,
                         int32_t error);
uint8_t RwTcpLifecycle_CheckTimeout(RwTcpLifecycle *lifecycle,
                                    uint32_t now_ms);
const char *RwTcpStateName(RwTcpState state);
const char *RwTcpFailureName(RwTcpFailure failure);

#endif
