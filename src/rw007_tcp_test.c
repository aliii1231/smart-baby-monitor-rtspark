#include "rw007_tcp_test.h"

#include "FreeRTOS.h"
#include "lwip/ip4_addr.h"
#include "lwip/pbuf.h"
#include "lwip/sys.h"
#include "lwip/tcp.h"
#include "lwip/tcpip.h"
#include "task.h"
#include "usart1_log.h"

#include <string.h>

#if defined(__has_include)
#if __has_include("rw007_tcp_test_config.h")
#include "rw007_tcp_test_config.h"
#endif
#endif
#ifndef RW007_TCP_TEST_SERVER_IPV4
#define RW007_TCP_TEST_SERVER_IPV4 "0.0.0.0"
#endif

#define RW007_TCP_TEST_POLL_INTERVAL 1U

static const uint8_t tcp_test_message[] = "RTSPARK_TCP_TEST\n";

static RwTcpLifecycle tcp_lifecycle;
static struct tcp_pcb *tcp_pcb;
static ip_addr_t tcp_server_address;
static uint8_t tcp_rx_buffer[sizeof(tcp_test_message) - 1U];
static uint8_t tcp_write_queued;
static uint8_t tcp_start_requested;
static volatile uint8_t tcp_link_down_requested;
static uint8_t tcp_link_down_callback_pending;
static RwTcpTestSnapshot tcp_snapshot;
static uint32_t tcp_connect_calls;
static volatile uint32_t tcp_connect_return;
static uint32_t tcp_connected_cb_count;
static uint32_t tcp_err_cb_count;
static uint32_t lwip_input_calls;
static uint32_t lwip_timeout_calls;
static uint32_t syn_tx_result;
static uint8_t syn_tx_capture_pending;

#define RW007_TCP_DIAG_NO_TX_RESULT 0x7FFFFFFFU

static void increment_diagnostic_counter(uint32_t *counter)
{
    taskENTER_CRITICAL();
    ++(*counter);
    taskEXIT_CRITICAL();
}

void RwTcpTest_DiagLwipInputCall(void)
{
    increment_diagnostic_counter(&lwip_input_calls);
}

void RwTcpTest_DiagLwipTimeoutCall(void)
{
    increment_diagnostic_counter(&lwip_timeout_calls);
}

void RwTcpTest_DiagLinkOutput(err_t result)
{
    taskENTER_CRITICAL();
    if (syn_tx_capture_pending != 0U) {
        syn_tx_result = (uint32_t)(int32_t)result;
        syn_tx_capture_pending = 0U;
    }
    taskEXIT_CRITICAL();
}

void RwTcpTest_LogDiagnostics(void)
{
    uint32_t calls;
    int32_t connect_result;
    uint32_t connected_callbacks;
    uint32_t error_callbacks;
    uint32_t input_calls;
    uint32_t timeout_calls;
    uint32_t tx_result;

    taskENTER_CRITICAL();
    calls = tcp_connect_calls;
    connect_result = (int32_t)tcp_connect_return;
    connected_callbacks = tcp_connected_cb_count;
    error_callbacks = tcp_err_cb_count;
    input_calls = lwip_input_calls;
    timeout_calls = lwip_timeout_calls;
    tx_result = syn_tx_result;
    taskEXIT_CRITICAL();

    USART1_Log("TCP diag: calls=%lu ret=%d conn_cb=%lu err_cb=%lu input=%lu timeout=%lu syn_tx=%lu\r\n",
               (unsigned long)calls, (int)connect_result,
               (unsigned long)connected_callbacks,
               (unsigned long)error_callbacks,
               (unsigned long)input_calls,
               (unsigned long)timeout_calls,
               (unsigned long)tx_result);
}

static void publish_snapshot_locked(void)
{
    tcp_snapshot.state = tcp_lifecycle.state;
    tcp_snapshot.failure = tcp_lifecycle.failure;
    tcp_snapshot.error = tcp_lifecycle.error;
    tcp_snapshot.expected_bytes = tcp_lifecycle.expected_bytes;
    tcp_snapshot.tx_bytes = tcp_lifecycle.tx_bytes;
    tcp_snapshot.rx_bytes = tcp_lifecycle.rx_bytes;
    tcp_snapshot.pcb_owned = tcp_lifecycle.pcb_owned;
}

static void publish_snapshot(void)
{
    taskENTER_CRITICAL();
    publish_snapshot_locked();
    taskEXIT_CRITICAL();
}

static void fail_from_task(RwTcpFailure failure, int32_t error)
{
    taskENTER_CRITICAL();
    RwTcpLifecycle_Fail(&tcp_lifecycle, failure, error);
    publish_snapshot_locked();
    taskEXIT_CRITICAL();
}

static void detach_callbacks(struct tcp_pcb *pcb)
{
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_sent(pcb, NULL);
    tcp_err(pcb, NULL);
    tcp_poll(pcb, NULL, 0U);
}

static void abort_from_core(struct tcp_pcb *pcb, RwTcpFailure failure,
                            int32_t error)
{
    if (pcb != NULL) {
        if (tcp_pcb == pcb) tcp_pcb = NULL;
        detach_callbacks(pcb);
        tcp_abort(pcb);
    }
    RwTcpLifecycle_Fail(&tcp_lifecycle, failure, error);
    publish_snapshot();
}

static err_t abort_from_callback(struct tcp_pcb *pcb, RwTcpFailure failure,
                                 int32_t error)
{
    abort_from_core(pcb, failure, error);
    return ERR_ABRT;
}

static RwTcpFailure failure_for_state(void)
{
    switch (tcp_lifecycle.state) {
    case RW_TCP_STATE_CONNECTING: return RW_TCP_FAILURE_CONNECT;
    case RW_TCP_STATE_SENDING: return RW_TCP_FAILURE_SEND;
    case RW_TCP_STATE_RECEIVING: return RW_TCP_FAILURE_RECEIVE;
    case RW_TCP_STATE_CLOSING: return RW_TCP_FAILURE_CLOSE;
    default: return RW_TCP_FAILURE_RECEIVE;
    }
}

static err_t try_send(struct tcp_pcb *pcb)
{
    err_t result;

    if (tcp_write_queued == 0U) {
        result = tcp_write(pcb, tcp_test_message,
                           (u16_t)(sizeof(tcp_test_message) - 1U),
                           TCP_WRITE_FLAG_COPY);
        if (result == ERR_MEM) return ERR_OK;
        if (result != ERR_OK)
            return abort_from_callback(pcb, RW_TCP_FAILURE_SEND, result);
        tcp_write_queued = 1U;
    }

    result = tcp_output(pcb);
    if (result == ERR_MEM) return ERR_OK;
    if (result != ERR_OK)
        return abort_from_callback(pcb, RW_TCP_FAILURE_SEND, result);
    return ERR_OK;
}

static err_t tcp_test_connected(void *arg, struct tcp_pcb *pcb, err_t error)
{
    increment_diagnostic_counter(&tcp_connected_cb_count);
    LWIP_UNUSED_ARG(arg);
    if (error != ERR_OK)
        return abort_from_callback(pcb, RW_TCP_FAILURE_CONNECT, error);
    if (RwTcpLifecycle_Connected(&tcp_lifecycle, sys_now()) == 0U)
        return abort_from_callback(pcb, RW_TCP_FAILURE_CONNECT, ERR_VAL);
    publish_snapshot();
    return try_send(pcb);
}

static err_t tcp_test_sent(void *arg, struct tcp_pcb *pcb, u16_t length)
{
    LWIP_UNUSED_ARG(arg);
    if (RwTcpLifecycle_AddTxAcked(&tcp_lifecycle, sys_now(), length) == 0U)
        return abort_from_callback(pcb, RW_TCP_FAILURE_SEND, ERR_VAL);
    publish_snapshot();
    return ERR_OK;
}

static err_t tcp_test_received(void *arg, struct tcp_pcb *pcb,
                               struct pbuf *packet, err_t error)
{
    u16_t copied;
    uint32_t remaining;
    LWIP_UNUSED_ARG(arg);

    if (error != ERR_OK) {
        if (packet != NULL) pbuf_free(packet);
        return abort_from_callback(pcb, RW_TCP_FAILURE_RECEIVE, error);
    }

    if (packet == NULL) {
        if (RwTcpLifecycle_PeerClosed(&tcp_lifecycle) == 0U)
            return abort_from_callback(pcb, RW_TCP_FAILURE_RECEIVE, ERR_CLSD);

        error = tcp_close(pcb);
        if (error != ERR_OK)
            return abort_from_callback(pcb, RW_TCP_FAILURE_CLOSE, error);

        tcp_pcb = NULL;
        if (RwTcpLifecycle_CloseQueued(&tcp_lifecycle) == 0U) {
            RwTcpLifecycle_Fail(&tcp_lifecycle, RW_TCP_FAILURE_CLOSE, ERR_VAL);
        }
        publish_snapshot();
        return ERR_OK;
    }

    if (tcp_lifecycle.state != RW_TCP_STATE_SENDING &&
        tcp_lifecycle.state != RW_TCP_STATE_RECEIVING) {
        pbuf_free(packet);
        return abort_from_callback(pcb, RW_TCP_FAILURE_BAD_RESPONSE, ERR_VAL);
    }

    remaining = tcp_lifecycle.expected_bytes - tcp_lifecycle.rx_bytes;
    if (packet->tot_len == 0U || packet->tot_len > remaining) {
        pbuf_free(packet);
        return abort_from_callback(pcb, RW_TCP_FAILURE_BAD_RESPONSE, ERR_VAL);
    }

    copied = pbuf_copy_partial(packet,
                               tcp_rx_buffer + tcp_lifecycle.rx_bytes,
                               packet->tot_len, 0U);
    if (copied != packet->tot_len) {
        pbuf_free(packet);
        return abort_from_callback(pcb, RW_TCP_FAILURE_RECEIVE, ERR_BUF);
    }

    tcp_recved(pcb, packet->tot_len);
    if (RwTcpLifecycle_AddRxBytes(&tcp_lifecycle, sys_now(),
                                  packet->tot_len) == 0U) {
        pbuf_free(packet);
        return abort_from_callback(pcb, RW_TCP_FAILURE_BAD_RESPONSE, ERR_VAL);
    }
    pbuf_free(packet);

    if (tcp_lifecycle.rx_bytes == tcp_lifecycle.expected_bytes &&
        memcmp(tcp_rx_buffer, tcp_test_message,
               sizeof(tcp_test_message) - 1U) != 0)
        return abort_from_callback(pcb, RW_TCP_FAILURE_BAD_RESPONSE, ERR_VAL);

    publish_snapshot();
    return ERR_OK;
}

static void tcp_test_error(void *arg, err_t error)
{
    increment_diagnostic_counter(&tcp_err_cb_count);
    LWIP_UNUSED_ARG(arg);
    tcp_pcb = NULL;
    RwTcpLifecycle_Fail(&tcp_lifecycle, failure_for_state(), error);
    publish_snapshot();
}

static err_t tcp_test_poll(void *arg, struct tcp_pcb *pcb)
{
    LWIP_UNUSED_ARG(arg);

    if (RwTcpLifecycle_CheckTimeout(&tcp_lifecycle, sys_now()) != 0U) {
        const RwTcpFailure failure = tcp_lifecycle.failure;
        return abort_from_callback(pcb, failure, 0);
    }

    if (tcp_lifecycle.state == RW_TCP_STATE_SENDING)
        return try_send(pcb);
    return ERR_OK;
}

static void tcp_test_start_core(void *arg)
{
    err_t result;
    LWIP_UNUSED_ARG(arg);

    if (RwTcpLifecycle_Begin(&tcp_lifecycle, sys_now(),
                             sizeof(tcp_test_message) - 1U) == 0U) {
        RwTcpLifecycle_Fail(&tcp_lifecycle, RW_TCP_FAILURE_RESOURCE, ERR_USE);
        publish_snapshot();
        return;
    }

    if (tcp_link_down_requested != 0U) {
        RwTcpLifecycle_Fail(&tcp_lifecycle, RW_TCP_FAILURE_DISCONNECTED, 0);
        publish_snapshot();
        return;
    }

    tcp_pcb = tcp_new();
    if (tcp_pcb == NULL) {
        RwTcpLifecycle_Fail(&tcp_lifecycle, RW_TCP_FAILURE_RESOURCE, ERR_MEM);
        publish_snapshot();
        return;
    }
    RwTcpLifecycle_SetPcbOwned(&tcp_lifecycle, 1U);
    tcp_write_queued = 0U;
    memset(tcp_rx_buffer, 0, sizeof(tcp_rx_buffer));
    tcp_arg(tcp_pcb, NULL);
    tcp_recv(tcp_pcb, tcp_test_received);
    tcp_sent(tcp_pcb, tcp_test_sent);
    tcp_err(tcp_pcb, tcp_test_error);
    tcp_poll(tcp_pcb, tcp_test_poll, RW007_TCP_TEST_POLL_INTERVAL);

    taskENTER_CRITICAL();
    syn_tx_result = RW007_TCP_DIAG_NO_TX_RESULT;
    syn_tx_capture_pending = 1U;
    ++tcp_connect_calls;
    taskEXIT_CRITICAL();
    result = tcp_connect(tcp_pcb, &tcp_server_address,
                         (u16_t)RW007_TCP_TEST_PORT, tcp_test_connected);
    tcp_connect_return = (uint32_t)(int32_t)result;
    if (result != ERR_OK) {
        taskENTER_CRITICAL();
        syn_tx_capture_pending = 0U;
        taskEXIT_CRITICAL();
        abort_from_core(tcp_pcb, RW_TCP_FAILURE_CONNECT, result);
        return;
    }
    publish_snapshot();
}

static void tcp_test_link_down_core(void *arg)
{
    LWIP_UNUSED_ARG(arg);
    taskENTER_CRITICAL();
    tcp_link_down_callback_pending = 0U;
    taskEXIT_CRITICAL();

    if (tcp_lifecycle.state == RW_TCP_STATE_IDLE ||
        tcp_lifecycle.state == RW_TCP_STATE_COMPLETE ||
        tcp_lifecycle.state == RW_TCP_STATE_FAILED)
        return;

    abort_from_core(tcp_pcb, RW_TCP_FAILURE_DISCONNECTED, 0);
}

err_t RwTcpTest_Start(void)
{
    ip4_addr_t server_ipv4;
    err_t result;

    taskENTER_CRITICAL();
    if (tcp_start_requested != 0U) {
        taskEXIT_CRITICAL();
        return ERR_USE;
    }
    tcp_start_requested = 1U;
    RwTcpLifecycle_Init(&tcp_lifecycle);
    publish_snapshot_locked();
    taskEXIT_CRITICAL();

    if (ip4addr_aton(RW007_TCP_TEST_SERVER_IPV4, &server_ipv4) == 0 ||
        ip4_addr_isany_val(server_ipv4) ||
        ip4_addr_ismulticast(&server_ipv4)) {
        fail_from_task(RW_TCP_FAILURE_CONFIG, ERR_VAL);
        return ERR_VAL;
    }
    ip_addr_copy_from_ip4(tcp_server_address, server_ipv4);

    result = tcpip_try_callback(tcp_test_start_core, NULL);
    if (result != ERR_OK) {
        fail_from_task(RW_TCP_FAILURE_RESOURCE, result);
        return result;
    }
    return ERR_OK;
}

err_t RwTcpTest_LinkDown(void)
{
    err_t result;

    taskENTER_CRITICAL();
    if (tcp_start_requested == 0U ||
        tcp_snapshot.state == RW_TCP_STATE_COMPLETE ||
        tcp_snapshot.state == RW_TCP_STATE_FAILED) {
        taskEXIT_CRITICAL();
        return ERR_OK;
    }
    tcp_link_down_requested = 1U;
    if (tcp_link_down_callback_pending != 0U) {
        taskEXIT_CRITICAL();
        return ERR_OK;
    }
    tcp_link_down_callback_pending = 1U;
    taskEXIT_CRITICAL();

    result = tcpip_try_callback(tcp_test_link_down_core, NULL);
    if (result != ERR_OK) {
        taskENTER_CRITICAL();
        tcp_link_down_callback_pending = 0U;
        taskEXIT_CRITICAL();
    }
    return result;
}

void RwTcpTest_GetSnapshot(RwTcpTestSnapshot *snapshot)
{
    if (snapshot == NULL) return;
    taskENTER_CRITICAL();
    *snapshot = tcp_snapshot;
    taskEXIT_CRITICAL();
}
