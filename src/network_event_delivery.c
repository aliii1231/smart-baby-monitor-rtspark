#include "network_event_delivery.h"

#include "app_tasks.h"
#include "network_event_http.h"
#include "network_event_retry.h"
#include "telemetry_http.h"
#include "lwip/ip4_addr.h"
#include "lwip/sys.h"
#include "lwip/tcp.h"
#include "lwip/tcpip.h"
#include "task.h"
#include "usart1_log.h"

#include <string.h>
#include <stdio.h>

#if defined(__has_include)
#if __has_include("network_event_config.h")
#include "network_event_config.h"
#endif
#endif

#ifndef NETWORK_EVENT_ENABLED
#define NETWORK_EVENT_ENABLED 0
#endif
#ifndef NETWORK_EVENT_BACKEND_IPV4
#define NETWORK_EVENT_BACKEND_IPV4 "0.0.0.0"
#endif
#ifndef NETWORK_EVENT_BACKEND_PORT
#define NETWORK_EVENT_BACKEND_PORT 8000U
#endif
#ifndef NETWORK_EVENT_PATH
#define NETWORK_EVENT_PATH "/events"
#endif
#ifndef NETWORK_EVENT_TIMEOUT_MS
#define NETWORK_EVENT_TIMEOUT_MS 5000U
#endif
#ifndef NETWORK_TELEMETRY_ENABLED
#define NETWORK_TELEMETRY_ENABLED 0
#endif
#ifndef NETWORK_TELEMETRY_DEVICE_ID
#define NETWORK_TELEMETRY_DEVICE_ID ""
#endif

#if NETWORK_TELEMETRY_ENABLED
static char telemetry_boot_id[33];
void NetworkEventDelivery_SetBootId(const uint32_t words[4])
{
    if (words != NULL)
        (void)snprintf(telemetry_boot_id, sizeof(telemetry_boot_id), "%08lx%08lx%08lx%08lx",
                       (unsigned long)words[0], (unsigned long)words[1],
                       (unsigned long)words[2], (unsigned long)words[3]);
}
#endif

#if NETWORK_EVENT_ENABLED
#if NETWORK_TELEMETRY_ENABLED
#define NETWORK_EVENT_TASK_STACK_WORDS 640U
#else
#define NETWORK_EVENT_TASK_STACK_WORDS 320U
#endif
#define NETWORK_EVENT_TASK_PRIORITY    1U
#if NETWORK_TELEMETRY_ENABLED
#define NETWORK_EVENT_REQUEST_CAPACITY 1200U
#else
#define NETWORK_EVENT_REQUEST_CAPACITY 320U
#endif
#define NETWORK_EVENT_RESPONSE_CAPACITY NETWORK_EVENT_HTTP_RESPONSE_MAX
#define NETWORK_EVENT_POLL_INTERVAL     1U

typedef enum
{
    DELIVERY_IDLE = 0U,
    DELIVERY_RUNNING,
    DELIVERY_SUCCESS,
    DELIVERY_FAILED
} DeliveryOutcome;

typedef struct
{
    RwLwipNetif *netif;
    TaskHandle_t task;
    struct tcp_pcb *pcb;
    ip_addr_t server_address;
    uint16_t server_port;
    AppEvent event;
    char request[NETWORK_EVENT_REQUEST_CAPACITY];
    size_t request_length;
    uint8_t response[NETWORK_EVENT_RESPONSE_CAPACITY];
    size_t response_length;
    uint32_t deadline_ms;
    volatile uint8_t active;
    volatile uint8_t response_success;
    volatile DeliveryOutcome outcome;
} NetworkEventClient;

static NetworkEventClient client;
static uint8_t client_started;

static err_t event_received(void *arg, struct tcp_pcb *pcb,
                            struct pbuf *packet, err_t error);

static void signal_outcome(NetworkEventClient *state,
                           DeliveryOutcome outcome,
                           uint8_t clear_active)
{
    taskENTER_CRITICAL();
    if (state->outcome == DELIVERY_RUNNING || outcome == DELIVERY_SUCCESS)
        state->outcome = outcome;
    if (clear_active != 0U)
        state->active = 0U;
    taskEXIT_CRITICAL();
    if (state->task != NULL)
        xTaskNotifyGive(state->task);
}

static DeliveryOutcome read_outcome(void)
{
    DeliveryOutcome outcome;
    taskENTER_CRITICAL();
    outcome = client.outcome;
    taskEXIT_CRITICAL();
    return outcome;
}

static uint8_t is_active(void)
{
    uint8_t active;
    taskENTER_CRITICAL();
    active = client.active;
    taskEXIT_CRITICAL();
    return active;
}

static uint8_t network_ready(void)
{
    RwDhcpLifecycle dhcp;
    RwLwipNetif_GetDhcpStatus(client.netif, &dhcp);
    return (uint8_t)(RwLwipNetif_IsConnected(client.netif) != 0U &&
                     dhcp.state == RW_DHCP_STATE_BOUND);
}

static void detach_callbacks(struct tcp_pcb *pcb)
{
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_sent(pcb, NULL);
    tcp_err(pcb, NULL);
    tcp_poll(pcb, NULL, 0U);
}

static void fail_and_abort_core(NetworkEventClient *state,
                                struct tcp_pcb *pcb)
{
    if (pcb != NULL)
    {
        if (state->pcb == pcb) state->pcb = NULL;
        detach_callbacks(pcb);
        tcp_abort(pcb);
    }
    signal_outcome(state, DELIVERY_FAILED, 1U);
}

static uint8_t close_success_core(NetworkEventClient *state,
                                 struct tcp_pcb *pcb)
{
    err_t result;
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_sent(pcb, NULL);
    tcp_err(pcb, NULL);
    tcp_poll(pcb, NULL, 0U);
    result = tcp_close(pcb);
    if (result != ERR_OK)
    {
        tcp_arg(pcb, state);
        tcp_recv(pcb, event_received);
        tcp_sent(pcb, NULL);
        tcp_err(pcb, NULL);
        tcp_poll(pcb, NULL, NETWORK_EVENT_POLL_INTERVAL);
        return 0U;
    }
    if (state->pcb == pcb) state->pcb = NULL;
    signal_outcome(state, DELIVERY_SUCCESS, 1U);
    return 1U;
}

static err_t event_connected(void *arg, struct tcp_pcb *pcb, err_t error)
{
    NetworkEventClient *state = (NetworkEventClient *)arg;
    err_t result;
    if (error != ERR_OK)
    {
        fail_and_abort_core(state, pcb);
        return ERR_ABRT;
    }
    result = tcp_write(pcb, state->request, (u16_t)state->request_length,
                       TCP_WRITE_FLAG_COPY);
    if (result == ERR_OK) result = tcp_output(pcb);
    if (result != ERR_OK)
    {
        fail_and_abort_core(state, pcb);
        return ERR_ABRT;
    }
    return ERR_OK;
}

static err_t event_received(void *arg, struct tcp_pcb *pcb,
                            struct pbuf *packet, err_t error)
{
    NetworkEventClient *state = (NetworkEventClient *)arg;
    if (error != ERR_OK)
    {
        if (packet != NULL) pbuf_free(packet);
        fail_and_abort_core(state, pcb);
        return ERR_ABRT;
    }
    if (packet == NULL)
    {
        if (state->response_success != 0U)
        {
            (void)close_success_core(state, pcb);
            return ERR_OK;
        }
        fail_and_abort_core(state, pcb);
        return ERR_ABRT;
    }
    if (packet->tot_len == 0U ||
        packet->tot_len > NETWORK_EVENT_RESPONSE_CAPACITY -
                              state->response_length)
    {
        pbuf_free(packet);
        fail_and_abort_core(state, pcb);
        return ERR_ABRT;
    }
    const u16_t copied = pbuf_copy_partial(
        packet, &state->response[state->response_length], packet->tot_len, 0U);
    if (copied != packet->tot_len)
    {
        pbuf_free(packet);
        fail_and_abort_core(state, pcb);
        return ERR_ABRT;
    }
    state->response_length += copied;
    tcp_recved(pcb, packet->tot_len);
    pbuf_free(packet);

    NetworkEventHttpResult parse_result = NetworkEventHttp_ParseResponse(
        state->response, state->response_length, NULL);
    if (parse_result == NETWORK_EVENT_HTTP_SUCCESS)
    {
        state->response_success = 1U;
        signal_outcome(state, DELIVERY_SUCCESS, 0U);
        if (close_success_core(state, pcb) != 0U)
            return ERR_OK;
        return ERR_OK;
    }
    if (parse_result == NETWORK_EVENT_HTTP_REJECTED ||
        parse_result == NETWORK_EVENT_HTTP_INVALID ||
        state->response_length >= sizeof(state->response))
    {
        fail_and_abort_core(state, pcb);
        return ERR_ABRT;
    }
    return ERR_OK;
}

static void event_error(void *arg, err_t error)
{
    NetworkEventClient *state = (NetworkEventClient *)arg;
    (void)error;
    state->pcb = NULL;
    signal_outcome(state,
                   state->response_success != 0U
                       ? DELIVERY_SUCCESS : DELIVERY_FAILED,
                   1U);
}

static err_t event_sent(void *arg, struct tcp_pcb *pcb, u16_t length)
{
    NetworkEventClient *state = (NetworkEventClient *)arg;
    (void)length;
    if (state->response_success != 0U)
        (void)close_success_core(state, pcb);
    return ERR_OK;
}

static err_t event_poll(void *arg, struct tcp_pcb *pcb)
{
    NetworkEventClient *state = (NetworkEventClient *)arg;
    if ((int32_t)(sys_now() - state->deadline_ms) >= 0)
    {
        fail_and_abort_core(state, pcb);
        return ERR_ABRT;
    }
    if (state->response_success != 0U)
        (void)close_success_core(state, pcb);
    return ERR_OK;
}

static void start_connection_core(void *arg)
{
    NetworkEventClient *state = (NetworkEventClient *)arg;
    if (state->active == 0U || state->pcb != NULL)
    {
        signal_outcome(state, DELIVERY_FAILED, 1U);
        return;
    }
    state->pcb = tcp_new();
    if (state->pcb == NULL)
    {
        signal_outcome(state, DELIVERY_FAILED, 1U);
        return;
    }
    tcp_arg(state->pcb, state);
    tcp_recv(state->pcb, event_received);
    tcp_sent(state->pcb, event_sent);
    tcp_err(state->pcb, event_error);
    tcp_poll(state->pcb, event_poll, NETWORK_EVENT_POLL_INTERVAL);
    err_t result = tcp_connect(state->pcb, &state->server_address,
                               state->server_port, event_connected);
    if (result != ERR_OK)
        fail_and_abort_core(state, state->pcb);
}

static void abort_connection_core(void *arg)
{
    NetworkEventClient *state = (NetworkEventClient *)arg;
    if (state->pcb != NULL)
    {
        struct tcp_pcb *pcb = state->pcb;
        state->pcb = NULL;
        detach_callbacks(pcb);
        tcp_abort(pcb);
    }
    signal_outcome(state,
                   state->response_success != 0U
                       ? DELIVERY_SUCCESS : DELIVERY_FAILED,
                   1U);
}

static void request_abort(void)
{
    for (uint8_t attempt = 0U; attempt < 10U && is_active() != 0U; ++attempt)
    {
        if (tcpip_try_callback(abort_connection_core, &client) == ERR_OK)
            return;
        vTaskDelay(pdMS_TO_TICKS(50U));
    }
}

static void NetworkEventTask(void *argument)
{
    NetworkEventRetry retry;
#if NETWORK_TELEMETRY_ENABLED
    uint32_t telemetry_sequence = 0U;
    TickType_t telemetry_due = xTaskGetTickCount();
#endif
    (void)argument;
    NetworkEventRetry_Init(&retry);

    for (;;)
    {
        AppEvent event;
        uint8_t sending_telemetry = 0U;
        if (network_ready() == 0U)
        {
            vTaskDelay(pdMS_TO_TICKS(500U));
            continue;
        }
        if (is_active() != 0U)
        {
            vTaskDelay(pdMS_TO_TICKS(100U));
            continue;
        }
#if NETWORK_TELEMETRY_ENABLED
        if ((int32_t)(xTaskGetTickCount() - telemetry_due) >= 0)
        {
            TelemetrySnapshot snapshot;
            AppTasks_GetTelemetry(&snapshot);
            int length = Telemetry_Format(client.request, sizeof(client.request), NETWORK_EVENT_BACKEND_IPV4,
                                          client.server_port, NETWORK_TELEMETRY_DEVICE_ID,
                                          telemetry_boot_id, telemetry_sequence++,
                                          (uint32_t)xTaskGetTickCount(), configTICK_RATE_HZ, &snapshot);
            telemetry_due = xTaskGetTickCount() + pdMS_TO_TICKS(30000U);
            if (length <= 0) { USART1_Log("Telemetry configuration invalid\r\n"); continue; }
            client.request_length = (size_t)length;
            sending_telemetry = 1U;
        }
#endif
        if (!sending_telemetry && AppTasks_PeekEvent(&event) == 0U)
        {
            NetworkEventRetry_Reset(&retry);
            vTaskDelay(pdMS_TO_TICKS(250U));
            continue;
        }

        if (!sending_telemetry && NetworkEventHttp_FormatRequest(
                NETWORK_EVENT_BACKEND_IPV4, client.server_port,
                NETWORK_EVENT_PATH, &event, client.request,
                320U, &client.request_length) == 0U)
        {
            USART1_Log("Network event endpoint/request configuration invalid\r\n");
            vTaskDelay(pdMS_TO_TICKS(30000U));
            continue;
        }
        if (!sending_telemetry) client.event = event;
        memset(client.response, 0, sizeof(client.response));
        client.response_length = 0U;
        client.response_success = 0U;
        client.deadline_ms = sys_now() + NETWORK_EVENT_TIMEOUT_MS;
        (void)ulTaskNotifyTake(pdTRUE, 0U);
        taskENTER_CRITICAL();
        client.outcome = DELIVERY_RUNNING;
        client.active = 1U;
        taskEXIT_CRITICAL();

        err_t start_result = tcpip_try_callback(start_connection_core, &client);
        if (start_result != ERR_OK)
            signal_outcome(&client, DELIVERY_FAILED, 1U);
        else
            (void)ulTaskNotifyTake(pdTRUE,
                                   pdMS_TO_TICKS(NETWORK_EVENT_TIMEOUT_MS));

        DeliveryOutcome outcome = read_outcome();
        if (outcome == DELIVERY_RUNNING)
        {
            request_abort();
            (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000U));
            outcome = read_outcome();
            if (outcome == DELIVERY_RUNNING)
            {
                taskENTER_CRITICAL();
                client.outcome = DELIVERY_FAILED;
                taskEXIT_CRITICAL();
                outcome = DELIVERY_FAILED;
            }
        }

        if (outcome == DELIVERY_SUCCESS)
        {
            if (sending_telemetry)
                USART1_Log("Telemetry delivered stack HWM=%lu words\r\n",
                           (unsigned long)uxTaskGetStackHighWaterMark(NULL));
            else if (AppTasks_AcknowledgeEvent(event.sequence) != 0U)
                USART1_Log("Network event delivered sequence=%lu\r\n",
                           (unsigned long)event.sequence);
            else
                USART1_Log("Network event success but queue head changed sequence=%lu\r\n",
                           (unsigned long)event.sequence);
            NetworkEventRetry_Reset(&retry);
        }
        else
        {
            const uint32_t delay_ms = NetworkEventRetry_NextDelayMs(&retry);
            USART1_Log("Network %s pending retry_ms=%lu\r\n",
                       sending_telemetry ? "telemetry" : "event",
                       (unsigned long)delay_ms);
            vTaskDelay(pdMS_TO_TICKS(delay_ms));
        }
    }
}

BaseType_t NetworkEventDelivery_Start(RwLwipNetif *netif)
{
    ip4_addr_t ipv4;
    if (netif == NULL || client_started != 0U ||
        ip4addr_aton(NETWORK_EVENT_BACKEND_IPV4, &ipv4) == 0 ||
        ip4_addr_isany_val(ipv4) ||
        NETWORK_EVENT_BACKEND_PORT == 0U || NETWORK_EVENT_TIMEOUT_MS == 0U ||
        NETWORK_EVENT_TIMEOUT_MS > 30000U)
        return pdFAIL;

    memset(&client, 0, sizeof(client));
    client.netif = netif;
    client.server_port = NETWORK_EVENT_BACKEND_PORT;
    ip_addr_copy_from_ip4(client.server_address, ipv4);
    if (xTaskCreate(NetworkEventTask, "net-event", NETWORK_EVENT_TASK_STACK_WORDS,
                    NULL, NETWORK_EVENT_TASK_PRIORITY, &client.task) != pdPASS)
        return pdFAIL;
    client_started = 1U;
    USART1_Log("Network event delivery enabled backend=%s:%u path=%s\r\n",
               NETWORK_EVENT_BACKEND_IPV4,
               (unsigned)NETWORK_EVENT_BACKEND_PORT,
               NETWORK_EVENT_PATH);
    return pdPASS;
}
#else
BaseType_t NetworkEventDelivery_Start(RwLwipNetif *netif)
{
    (void)netif;
    USART1_Log("Network event delivery disabled; configure include/network_event_config.h\r\n");
    return pdPASS;
}
#endif
