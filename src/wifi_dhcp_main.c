#include "clock_config.h"
#include "rw007_lwip_netif.h"
#include "rw007_transport.h"
#include "spi2_bus.h"
#include "stm32f4xx_hal.h"
#include "usart1_log.h"

#include "lwip/tcpip.h"
#include "lwip/ip4_addr.h"
#include "task.h"
#include "semphr.h"
#if defined(PHASE6_APP_INTEGRATION) && PHASE6_APP_INTEGRATION
#include "app_event_buffer.h"
#include "app_tasks.h"
#include "network_event_delivery.h"
#endif

#include <string.h>

#ifndef RW007_TCP_TEST_ENABLE
#define RW007_TCP_TEST_ENABLE 0
#endif
#if RW007_TCP_TEST_ENABLE
#include "rw007_tcp_test.h"
#endif

#if defined(__has_include)
#if __has_include("wifi_credentials.h")
#include "wifi_credentials.h"
#define RW007_LOCAL_CREDENTIALS_PRESENT 1
#endif
#endif
#ifndef RW007_LOCAL_CREDENTIALS_PRESENT
#define RW007_LOCAL_CREDENTIALS_PRESENT 0
#endif
#ifndef RW007_JOIN_ENABLE
#define RW007_JOIN_ENABLE 0
#endif
#if RW007_LOCAL_CREDENTIALS_PRESENT && RW007_JOIN_ENABLE
_Static_assert(sizeof(RW007_TARGET_SSID) <= RW_CMD_JOIN_MAX_SSID_LENGTH + 1U,
               "local JOIN SSID exceeds the 32-byte limit");
_Static_assert(sizeof(RW007_TARGET_PASSWORD) <=
               RW_CMD_JOIN_PASSWORD_MAX_LENGTH + 1U,
               "local JOIN password exceeds the 31-byte limit");
#endif

#define WIFI_WORKER_STACK_WORDS 1024U
#define WIFI_WORKER_PRIORITY 2U
#define WIFI_LOG_INTERVAL_MS 1000U
#define RW007_JOIN_TIMEOUT_MS 15000UL
#define RW007_COMMAND_TIMEOUT_MS 2000UL
#define RW007_SCAN_TIMEOUT_MS 15000UL
#define RW007_SCAN_WAIT_MS 250U
#define RW007_RECONNECT_POLL_MS 1000U

static IWDG_HandleTypeDef watchdog;
static RNG_HandleTypeDef entropy_rng;
static RwTransport transport;
static RwLwipNetif netif_adapter;
static TaskHandle_t worker_handle;
static volatile err_t netif_init_result = ERR_IF;
static RwWifiState wifi_state = RW_WIFI_STATE_IDENTIFIED;
static RwScanSummary scan_summary;
static RwJoinAttempt join_attempt;
static RwReconnectPolicy reconnect_policy;
static uint8_t join_attempted;
static uint32_t join_attempt_generation;
static uint8_t tx_packet[RW_PACKET_SIZE];
static uint8_t rx_packet[RW_PACKET_SIZE];
static uint8_t command_value[8];
static uint8_t empty_packet[RW_PACKET_SIZE];
#if RW007_TCP_TEST_ENABLE
static uint8_t tcp_test_start_attempted;
static uint8_t tcp_test_diagnostics_logged;
#endif

#if defined(PHASE6_LCD_ENABLE) && PHASE6_LCD_ENABLE
static DisplayWifiState ToDisplayWifiState(RwWifiState state)
{
    switch (state)
    {
    case RW_WIFI_STATE_IDENTIFIED: return DISPLAY_WIFI_IDENTIFIED;
    case RW_WIFI_STATE_STATION: return DISPLAY_WIFI_STATION;
    case RW_WIFI_STATE_ASSOCIATING: return DISPLAY_WIFI_CONNECTING;
    case RW_WIFI_STATE_CONNECTED: return DISPLAY_WIFI_CONNECTED;
    case RW_WIFI_STATE_DISCONNECTED: return DISPLAY_WIFI_DISCONNECTED;
    case RW_WIFI_STATE_FAULT: return DISPLAY_WIFI_FAULT;
    default: return DISPLAY_WIFI_UNKNOWN;
    }
}

static DisplayNetworkState ToDisplayNetworkState(RwWifiState wifi,
                                                   RwDhcpState dhcp,
                                                   uint8_t link_is_up)
{
    if (wifi == RW_WIFI_STATE_FAULT)
        return DISPLAY_NETWORK_FAULT;
    if (wifi == RW_WIFI_STATE_DISCONNECTED ||
        dhcp == RW_DHCP_STATE_DISCONNECTED)
        return DISPLAY_NETWORK_DISCONNECTED;
    if (wifi != RW_WIFI_STATE_CONNECTED)
        return DISPLAY_NETWORK_ASSOCIATING;
    if (link_is_up == 0U)
        return DISPLAY_NETWORK_FAULT;
    switch (dhcp)
    {
    case RW_DHCP_STATE_BOUND: return DISPLAY_NETWORK_READY;
    case RW_DHCP_STATE_ACQUIRING:
    case RW_DHCP_STATE_REACQUIRING:
    case RW_DHCP_STATE_OFF: return DISPLAY_NETWORK_DHCP;
    case RW_DHCP_STATE_TIMED_OUT:
    case RW_DHCP_STATE_START_FAILED: return DISPLAY_NETWORK_FAULT;
    case RW_DHCP_STATE_DISCONNECTED:
    default: return DISPLAY_NETWORK_UNKNOWN;
    }
}
#endif

static void finalize_join_attempt(void)
{
    Rw_JoinAttemptClose(&join_attempt);
    join_attempted = 0U;
}

static uint32_t schedule_reconnect(void)
{
    const uint32_t delay_ms = Rw_ReconnectPolicySchedule(
        &reconnect_policy, HAL_GetTick());
    if (reconnect_policy.failures >= 6U)
        USART1_Log("RW007 reconnect backoff capped retry_ms=%lu\r\n",
                   (unsigned long)delay_ms);
    else
        USART1_Log("RW007 reconnect backoff failures=%u retry_ms=%lu\r\n",
                   (unsigned)reconnect_policy.failures,
                   (unsigned long)delay_ms);
    return delay_ms;
}

extern UBaseType_t sys_arch_tcpip_stack_high_water_mark(void);

void LwipPlatformAssert(const char *message, const char *file, int line)
{
    USART1_Log("lwIP assertion: %s (%s:%d)\r\n", message, file, line);
    Error_Handler();
}

#if !defined(PHASE6_APP_INTEGRATION) || !PHASE6_APP_INTEGRATION
void vApplicationMallocFailedHook(void)
{
    USART1_Log("FreeRTOS heap allocation failed\r\n");
    Error_Handler();
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *task_name)
{
    (void)task;
    USART1_Log("FreeRTOS stack overflow: %s\r\n",
               task_name != NULL ? task_name : "unknown");
    Error_Handler();
}
#endif

static void tcpip_init_done(void *arg)
{
    RwLwipNetif *adapter = (RwLwipNetif *)arg;
    netif_init_result = RwLwipNetif_Add(adapter);
    xTaskNotifyGive(worker_handle);
}

static RwStatus apply_callback(const RwCallback *callback)
{
    if (callback == NULL) return RW_BAD_LENGTH;
    if (callback->kind == RW_CALLBACK_SCAN_AP ||
        callback->kind == RW_CALLBACK_SCAN_DONE)
        return Rw_ScanSummaryRecord(&scan_summary, callback);
    if (callback->kind == RW_CALLBACK_UNKNOWN) {
        USART1_Log("RW007 callback ignored: unknown event=%lu\r\n",
                   (unsigned long)callback->event_id);
        return RW_OK;
    }

    RwWifiState previous_state = wifi_state;
    RwStatus status = join_attempt.open != 0U
        ? Rw_JoinAttemptApply(&join_attempt, &wifi_state, callback,
                             HAL_GetTick(), NULL)
        : Rw_WifiApplyCallback(&wifi_state, callback);
    if (status == RW_UNEXPECTED) {
        USART1_Log("RW007 callback ignored kind=%s state=%s\r\n",
                   Rw_CallbackName(callback->kind),
                   Rw_WifiStateName(wifi_state));
        return RW_OK;
    }
    if (status == RW_REMOTE_ERROR) {
        USART1_Log("RW007 callback outcome=%s state=%s\r\n",
                   Rw_CallbackName(callback->kind),
                   Rw_WifiStateName(wifi_state));
        status = RW_OK;
    }
    if (wifi_state != previous_state) {
#if defined(PHASE6_APP_INTEGRATION) && PHASE6_APP_INTEGRATION
        AppTasks_RecordEvent(APP_EVENT_WIFI_STATE, (int32_t)wifi_state);
#endif
        if (wifi_state == RW_WIFI_STATE_CONNECTED) {
            Rw_ReconnectPolicyReset(&reconnect_policy);
            USART1_Log("RW007 ASSOCIATED\r\n");
        } else if (previous_state == RW_WIFI_STATE_CONNECTED &&
                   wifi_state == RW_WIFI_STATE_DISCONNECTED) {
            finalize_join_attempt();
            USART1_Log("RW007 DISCONNECTED\r\n");
            (void)schedule_reconnect();
        }
        const uint8_t connected =
            wifi_state == RW_WIFI_STATE_CONNECTED ? 1U : 0U;
        err_t link_result =
            RwLwipNetif_SetConnected(&netif_adapter, connected);
        if (link_result != ERR_OK) {
            wifi_state = RW_WIFI_STATE_FAULT;
            (void)RwLwipNetif_SetConnected(&netif_adapter, 0U);
#if defined(PHASE6_LCD_ENABLE) && PHASE6_LCD_ENABLE
            AppTasks_UpdateDisplayWifiState(ToDisplayWifiState(wifi_state));
#endif
            return RW_IO_ERROR;
        }
#if defined(PHASE6_LCD_ENABLE) && PHASE6_LCD_ENABLE
        AppTasks_UpdateDisplayWifiState(ToDisplayWifiState(wifi_state));
#endif
        USART1_Log("RW007 Wi-Fi state=%s link_request=%s\r\n",
                   Rw_WifiStateName(wifi_state),
                   connected != 0U ? "UP" : "DOWN");
    }
    return status;
}

static RwStatus process_rx_packet(const uint8_t *packet, size_t length,
                                 uint8_t *handled)
{
    RwLwipRxKind kind;
    RwCallback callback;
    size_t frame_length = 0U;
    if (handled == NULL) return RW_BAD_LENGTH;
    *handled = 0U;

    RwStatus status = RwLwipFrame_ClassifyRx(packet, length, &kind,
                                              &frame_length, &callback);
    if (status == RW_UNEXPECTED) return RW_UNEXPECTED;
    if (status != RW_OK) return status;
    *handled = 1U;

    if (kind == RW_LWIP_RX_STATION_ETHERNET) {
        if (wifi_state != RW_WIFI_STATE_CONNECTED) {
            USART1_Log("RW007 netif RX drop: link down\r\n");
            return RW_OK;
        }
        err_t input_status = RwLwipNetif_Input(&netif_adapter, packet, length);
        if (input_status != ERR_OK) {
            USART1_Log("RW007 netif RX drop err=%d len=%lu\r\n",
                       (int)input_status, (unsigned long)frame_length);
        }
        return RW_OK;
    }
    if (kind == RW_LWIP_RX_CALLBACK) return apply_callback(&callback);
    return RW_UNEXPECTED;
}

static RwStatus run_command_packet(uint32_t command, uint16_t tx_length,
                                   size_t *value_length)
{
    if (value_length == NULL) return RW_BAD_LENGTH;
    *value_length = 0U;
    uint16_t send_length = tx_length;
    uint32_t started = HAL_GetTick();
    do {
        uint16_t received = 0U;
        RwStatus status = Rw_Exchange(&transport, Spi2Bus_Io(), tx_packet,
                                      send_length, rx_packet,
                                      sizeof(rx_packet), &received);
        send_length = 0U;
        Rw_SecureClear(tx_packet, sizeof(tx_packet));
        if (status != RW_OK) return status;
        if (received != 0U) {
            uint8_t handled = 0U;
            status = process_rx_packet(rx_packet, received, &handled);
            if (handled != 0U) {
                if (status != RW_OK) return status;
                if (transport.pending == 0U)
                    vTaskDelay(pdMS_TO_TICKS(2U));
                continue;
            }
            if (status != RW_UNEXPECTED) return status;

            RwResponseDiagnostics diagnostics;
            status = Rw_ResponseEx(rx_packet, received, command,
                                   command_value, sizeof(command_value),
                                   value_length, &diagnostics);
            if (status != RW_UNEXPECTED) return status;
        }
        if (transport.pending == 0U)
            vTaskDelay(pdMS_TO_TICKS(2U));
    } while ((uint32_t)(HAL_GetTick() - started) <
             RW007_COMMAND_TIMEOUT_MS);
    Rw_SecureClear(tx_packet, sizeof(tx_packet));
    return RW_TIMEOUT;
}

static RwStatus run_command(uint32_t command, size_t *value_length)
{
    RwStatus status = Rw_Command(tx_packet, command);
    if (status != RW_OK) return status;
    return run_command_packet(command, 16U, value_length);
}

static RwStatus set_station_mode(size_t *value_length)
{
    size_t packet_length = 0U;
    RwStatus status = Rw_EncodeSetStationMode(tx_packet, sizeof(tx_packet),
                                               &packet_length);
    if (status != RW_OK || packet_length > UINT16_MAX)
        return RW_BAD_LENGTH;
    return run_command_packet(RW_CMD_SET_MODE, (uint16_t)packet_length,
                              value_length);
}

static RwStatus collect_scan_callbacks(void)
{
    const uint32_t started = HAL_GetTick();
    while ((scan_summary.complete == 0U || transport.pending != 0U) &&
           (uint32_t)(HAL_GetTick() - started) < RW007_SCAN_TIMEOUT_MS) {
        if (transport.pending == 0U &&
            ulTaskNotifyTake(pdTRUE,
                             pdMS_TO_TICKS(RW007_SCAN_WAIT_MS)) == 0U)
            continue;

        uint8_t budget = transport.pending != 0U
            ? Rw_ScanDrainBudget(transport.pending) : 1U;
        if (budget == 0U) return RW_BAD_PACKET;
        for (uint8_t i = 0U; i < budget; ++i) {
            uint16_t received = 0U;
            RwStatus status = Rw_Exchange(&transport, Spi2Bus_Io(),
                                          empty_packet, 0U, rx_packet,
                                          sizeof(rx_packet), &received);
            if (status == RW_TIMEOUT || status == RW_NOT_READY) break;
            if (status != RW_OK) return status;
            if (received != 0U) {
                uint8_t handled = 0U;
                status = process_rx_packet(rx_packet, received, &handled);
                if (handled == 0U || status != RW_OK)
                    return status == RW_OK ? RW_UNEXPECTED : status;
            }
            if (transport.pending == 0U) break;
        }
        (void)HAL_IWDG_Refresh(&watchdog);
    }
    return scan_summary.complete != 0U && transport.pending == 0U
        ? RW_OK : RW_TIMEOUT;
}

static RwStatus scan_access_points(void)
{
    size_t packet_length = 0U;
    size_t value_length = 0U;
    Rw_ScanSummaryReset(&scan_summary);
    RwStatus status = Rw_EncodeScan(tx_packet, sizeof(tx_packet),
                                   &packet_length);
    if (status != RW_OK || packet_length > UINT16_MAX)
        return status == RW_OK ? RW_BAD_LENGTH : status;
    status = run_command_packet(RW_CMD_SCAN, (uint16_t)packet_length,
                                &value_length);
    if (status != RW_OK) return status;
    return collect_scan_callbacks();
}

static RwStatus wait_for_association(void)
{
    for (;;) {
        if (wifi_state == RW_WIFI_STATE_CONNECTED) return RW_OK;
        if (wifi_state == RW_WIFI_STATE_DISCONNECTED ||
            wifi_state == RW_WIFI_STATE_FAULT)
            return RW_REMOTE_ERROR;
        if (Rw_JoinAttemptExpired(&join_attempt, HAL_GetTick()) != 0U) {
            Rw_WifiAssociationTimeout(&wifi_state);
            Rw_JoinAttemptClose(&join_attempt);
            return RW_TIMEOUT;
        }

        uint32_t elapsed =
            (uint32_t)(HAL_GetTick() - join_attempt.start_tick);
        uint32_t remaining = join_attempt.timeout_ms - elapsed;
        uint32_t wait_ms = remaining < RW007_SCAN_WAIT_MS
            ? remaining : RW007_SCAN_WAIT_MS;
        if (transport.pending == 0U &&
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms)) == 0U)
            continue;

        uint8_t budget = transport.pending != 0U
            ? Rw_ScanDrainBudget(transport.pending) : 1U;
        if (budget == 0U) {
            wifi_state = RW_WIFI_STATE_FAULT;
            Rw_JoinAttemptClose(&join_attempt);
            return RW_BAD_PACKET;
        }
        for (uint8_t i = 0U; i < budget; ++i) {
            uint16_t received = 0U;
            RwStatus status = Rw_Exchange(&transport, Spi2Bus_Io(),
                                          empty_packet, 0U, rx_packet,
                                          sizeof(rx_packet), &received);
            if (status == RW_TIMEOUT || status == RW_NOT_READY) break;
            if (status != RW_OK) {
                wifi_state = RW_WIFI_STATE_FAULT;
                Rw_JoinAttemptClose(&join_attempt);
                return status;
            }
            if (received != 0U) {
                uint8_t handled = 0U;
                status = process_rx_packet(rx_packet, received, &handled);
                if (handled == 0U || status != RW_OK) {
                    wifi_state = RW_WIFI_STATE_FAULT;
                    Rw_JoinAttemptClose(&join_attempt);
                    return status == RW_OK ? RW_UNEXPECTED : status;
                }
            }
            if (wifi_state == RW_WIFI_STATE_CONNECTED) return RW_OK;
            if (wifi_state == RW_WIFI_STATE_DISCONNECTED ||
                wifi_state == RW_WIFI_STATE_FAULT)
                return RW_REMOTE_ERROR;
            if (transport.pending == 0U) break;
        }
        (void)HAL_IWDG_Refresh(&watchdog);
    }
}

static RwStatus join_scanned_access_point(void)
{
#if RW007_LOCAL_CREDENTIALS_PRESENT && RW007_JOIN_ENABLE
    uint8_t target_ssid[] = RW007_TARGET_SSID;
    uint8_t target_password[] = RW007_TARGET_PASSWORD;
    RwAccessPoint selected = {0};
    size_t packet_length = 0U;
    size_t value_length = 0U;
    RwStatus status;

    status = Rw_ClaimJoinAttempt(&join_attempted, wifi_state);
    if (status != RW_OK) goto cleanup;
    status = scan_access_points();
    if (status != RW_OK) goto cleanup;

    RwApSelectionStatus selection = Rw_SelectAccessPoint(
        &scan_summary, target_ssid, sizeof(target_ssid) - 1U, &selected);
    if (selection != RW_AP_SELECT_OK) {
        USART1_Log("RW007 JOIN selection=%s\r\n",
                   Rw_ApSelectionStatusName(selection));
        status = RW_BAD_PACKET;
        goto cleanup;
    }
    status = Rw_EncodeJoin(tx_packet, sizeof(tx_packet), selected.ssid,
                           selected.ssid_length, selected.bssid,
                           selected.security, (uint8_t)selected.channel,
                           target_password, sizeof(target_password) - 1U,
                           &packet_length);
    if (status != RW_OK || packet_length > UINT16_MAX) {
        if (status == RW_OK) status = RW_BAD_LENGTH;
        goto cleanup;
    }
    status = Rw_WifiBeginAssociation(&wifi_state);
    if (status != RW_OK) goto cleanup;
    ++join_attempt_generation;
    if (join_attempt_generation == 0U) ++join_attempt_generation;
    status = Rw_JoinAttemptBegin(&join_attempt, join_attempt_generation,
                                 RW007_JOIN_TIMEOUT_MS);
    if (status != RW_OK) {
        wifi_state = RW_WIFI_STATE_FAULT;
        goto cleanup;
    }
    status = run_command_packet(RW_CMD_JOIN, (uint16_t)packet_length,
                                &value_length);
    RwStatus ack_status = Rw_JoinAttemptAck(&join_attempt, &wifi_state,
                                             status, HAL_GetTick());
    if (status != RW_OK || ack_status != RW_OK) {
        if (status == RW_OK) status = ack_status;
        wifi_state = RW_WIFI_STATE_FAULT;
        Rw_JoinAttemptClose(&join_attempt);
        goto cleanup;
    }
    if (wifi_state == RW_WIFI_STATE_FAULT) {
        status = RW_REMOTE_ERROR;
        Rw_JoinAttemptClose(&join_attempt);
        goto cleanup;
    }
    status = wait_for_association();
    if (status == RW_OK)
        USART1_Log("RW007 JOIN result=ASSOCIATED\r\n");

cleanup:
    if (wifi_state != RW_WIFI_STATE_CONNECTED)
        Rw_JoinAttemptClose(&join_attempt);
    Rw_SecureClear(target_ssid, sizeof(target_ssid));
    Rw_SecureClear(target_password, sizeof(target_password));
    Rw_SecureClear(&selected, sizeof(selected));
    Rw_SecureClear(tx_packet, sizeof(tx_packet));
    if (status != RW_OK)
        USART1_Log("RW007 JOIN state=%s status=%s\r\n",
                   Rw_WifiStateName(wifi_state), Rw_StatusName(status));
    return status;
#else
    USART1_Log("RW007 JOIN skipped: local credentials unavailable or disabled\r\n");
    return RW_OK;
#endif
}

static void run_network_exchange(const uint8_t *tx, uint16_t tx_length)
{
    uint16_t received = 0U;
    RwStatus status = Rw_Exchange(&transport, Spi2Bus_Io(), tx, tx_length,
                                  rx_packet, sizeof(rx_packet), &received);
    if (status != RW_OK) {
        uint8_t payload_attempted = 0U;
        if (transport.trace.count != 0U) {
            const RwAttemptTrace *last =
                &transport.trace.attempts[transport.trace.count - 1U];
            payload_attempted = last->payload_attempted;
        }
        if (tx_length != 0U) {
            USART1_Log("RW007 netif TX=%s status=%s clocks=%u\r\n",
                       payload_attempted != 0U ? "UNCERTAIN" : "NOT_SENT",
                       Rw_StatusName(status), (unsigned)payload_attempted);
        }
        if ((tx_length == 0U &&
             (status == RW_TIMEOUT || status == RW_NOT_READY)) ||
            (tx_length != 0U && payload_attempted == 0U &&
             status == RW_NOT_READY))
            return;
        wifi_state = RW_WIFI_STATE_FAULT;
        (void)RwLwipNetif_SetConnected(&netif_adapter, 0U);
        USART1_Log("RW007 netif fault status=%s\r\n",
                   Rw_StatusName(status));
        return;
    }
    if (received != 0U) {
        uint8_t handled = 0U;
        status = process_rx_packet(rx_packet, received, &handled);
        if (handled == 0U || status != RW_OK) {
            wifi_state = RW_WIFI_STATE_FAULT;
            err_t link_result =
                RwLwipNetif_SetConnected(&netif_adapter, 0U);
            USART1_Log("RW007 netif RX packet=%s handled=%u\r\n",
                       Rw_StatusName(status), (unsigned)handled);
            if (link_result != ERR_OK)
                USART1_Log("RW007 netif link-down callback err=%d\r\n",
                           (int)link_result);
        }
    }
}

static void enter_fault(const char *stage, RwStatus status)
{
    USART1_Log("DHCP scaffold fault stage=%s status=%s\r\n",
               stage, Rw_StatusName(status));
    for (;;) {
        (void)HAL_IWDG_Refresh(&watchdog);
        vTaskDelay(pdMS_TO_TICKS(WIFI_LOG_INTERVAL_MS));
    }
}

static void enter_netif_fault(const char *stage, err_t status)
{
    USART1_Log("DHCP scaffold fault stage=%s err=%d\r\n", stage, (int)status);
    for (;;) {
        (void)HAL_IWDG_Refresh(&watchdog);
        vTaskDelay(pdMS_TO_TICKS(WIFI_LOG_INTERVAL_MS));
    }
}

static void init_watchdog(void)
{
    watchdog.Instance = IWDG;
    watchdog.Init.Prescaler = IWDG_PRESCALER_64;
    watchdog.Init.Reload = 3999U;
    if (HAL_IWDG_Init(&watchdog) != HAL_OK) {
        Error_Handler();
    }
}

static uint8_t entropy_error_active(void)
{
    return (uint8_t)(
        __HAL_RNG_GET_FLAG(&entropy_rng, RNG_FLAG_CECS) != RESET ||
        __HAL_RNG_GET_FLAG(&entropy_rng, RNG_FLAG_SECS) != RESET);
}

uint32_t LwipPlatformRandom32(void)
{
    uint32_t value = 0U;
    if (HAL_RNG_GenerateRandomNumber(&entropy_rng, &value) != HAL_OK ||
        entropy_error_active() != 0U) {
        USART1_Log("STM32 RNG failure; lwIP halted\r\n");
        Error_Handler();
        for (;;) { }
    }
    return value;
}

static void init_entropy(void)
{
    entropy_rng.Instance = RNG;
    __HAL_RCC_RNG_CLK_ENABLE();
    if (HAL_RNG_Init(&entropy_rng) != HAL_OK)
        enter_fault("rng_init", RW_IO_ERROR);
    (void)LwipPlatformRandom32();
    USART1_Log("STM32 RNG init=OK\r\n");
}

static void wifi_worker(void *arg)
{
    uint8_t mac[6];
    size_t value_length = 0U;
    RwStatus status;
    TickType_t wake_tick;
    TickType_t disconnected_poll_tick;
    uint8_t last_logged_link_up = 0U;
    RwDhcpState last_logged_dhcp_state = RW_DHCP_STATE_OFF;
    (void)arg;

    init_watchdog();
    status = Spi2Bus_InitAndReset(xTaskGetCurrentTaskHandle());
    if (status != RW_OK) enter_fault("reset", status);
    init_entropy();
#if defined(PHASE6_APP_INTEGRATION) && PHASE6_APP_INTEGRATION && defined(NETWORK_TELEMETRY_ENABLED) && NETWORK_TELEMETRY_ENABLED
    {
        uint32_t boot_words[4];
        for (unsigned i = 0; i < 4U; ++i) boot_words[i] = LwipPlatformRandom32();
        NetworkEventDelivery_SetBootId(boot_words);
    }
#endif

    status = run_command(RW_CMD_INIT, &value_length);
    if (status != RW_OK) enter_fault("init", status);
    USART1_Log("RW007 INIT=OK\r\n");

    status = set_station_mode(&value_length);
    if (status != RW_OK) enter_fault("station_mode", status);
    wifi_state = RW_WIFI_STATE_STATION;
    USART1_Log("RW007 mode=STATION\r\n");

    status = run_command(RW_CMD_MAC, &value_length);
    if (status != RW_OK || value_length != sizeof(mac))
        enter_fault("mac", status == RW_OK ? RW_BAD_LENGTH : status);
    memcpy(mac, command_value, sizeof(mac));
    memset(command_value, 0, sizeof(command_value));
    if (Rw_IsValidUnicastMac(mac) == 0U)
        enter_fault("mac_validation", RW_BAD_PACKET);

    err_t netif_result = RwLwipNetif_Create(&netif_adapter, mac);
    if (netif_result != ERR_OK) enter_netif_fault("netif_create", netif_result);
    memset(mac, 0, sizeof(mac));

    tcpip_init(tcpip_init_done, &netif_adapter);
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000U)) == 0U)
        enter_fault("tcpip_init_timeout", RW_TIMEOUT);
    if (netif_init_result != ERR_OK)
        enter_netif_fault("netif_add", netif_init_result);

    USART1_Log("lwIP ready netif=DOWN DHCP=OFF\r\n");
#if defined(PHASE6_APP_INTEGRATION) && PHASE6_APP_INTEGRATION
    if (NetworkEventDelivery_Start(&netif_adapter) != pdPASS)
        USART1_Log("Network event task unavailable; queued events retained\r\n");
#endif
    Rw_ReconnectPolicyReset(&reconnect_policy);
    status = join_scanned_access_point();
    if (status != RW_OK || wifi_state != RW_WIFI_STATE_CONNECTED) {
        if (status == RW_OK) status = RW_NOT_READY;
        finalize_join_attempt();
        wifi_state = RW_WIFI_STATE_DISCONNECTED;
        (void)RwLwipNetif_SetConnected(&netif_adapter, 0U);
        USART1_Log("RW007 initial association failed status=%s\r\n",
                   Rw_StatusName(status));
        (void)schedule_reconnect();
    }
    wake_tick = xTaskGetTickCount();
    disconnected_poll_tick = wake_tick;
    for (;;) {
        RwLwipTxPacket queued;
        if (RwLwipNetif_TxDequeue(&netif_adapter, &queued, 0U) == pdTRUE) {
            if (wifi_state == RW_WIFI_STATE_CONNECTED) {
                run_network_exchange(queued.packet, queued.length);
            } else {
                USART1_Log("RW007 netif TX dropped state=%s\r\n",
                           Rw_WifiStateName(wifi_state));
            }
            memset(&queued, 0, sizeof(queued));
        } else if (wifi_state == RW_WIFI_STATE_CONNECTED) {
            run_network_exchange(empty_packet, 0U);
        } else {
            const TickType_t now = xTaskGetTickCount();
            const uint8_t irq_pending =
                (uint8_t)(ulTaskNotifyTake(pdTRUE, 0U) != 0U);
            const uint8_t periodic_poll =
                (uint8_t)((TickType_t)(now - disconnected_poll_tick) >=
                          pdMS_TO_TICKS(RW007_RECONNECT_POLL_MS));
            if (transport.pending != 0U || irq_pending != 0U ||
                Spi2Bus_ReadyLevel() == 0U || periodic_poll != 0U) {
                run_network_exchange(empty_packet, 0U);
                disconnected_poll_tick = xTaskGetTickCount();
            } else {
                vTaskDelay(pdMS_TO_TICKS(10U));
            }
        }
        if (wifi_state != RW_WIFI_STATE_CONNECTED &&
            RwLwipNetif_IsConnected(&netif_adapter) != 0U) {
            err_t link_result =
                RwLwipNetif_SetConnected(&netif_adapter, 0U);
            if (link_result != ERR_OK)
                USART1_Log("RW007 netif link-down retry err=%d\r\n",
                           (int)link_result);
        }

        if (wifi_state == RW_WIFI_STATE_FAULT) {
            finalize_join_attempt();
            wifi_state = RW_WIFI_STATE_DISCONNECTED;
            (void)RwLwipNetif_SetConnected(&netif_adapter, 0U);
            USART1_Log("RW007 connection fault; entering bounded retry\r\n");
            if (reconnect_policy.armed == 0U)
                (void)schedule_reconnect();
        } else if (wifi_state == RW_WIFI_STATE_DISCONNECTED &&
                   reconnect_policy.armed == 0U) {
            (void)schedule_reconnect();
        }

        if (wifi_state == RW_WIFI_STATE_DISCONNECTED &&
            Rw_ReconnectPolicyTakeDue(&reconnect_policy, HAL_GetTick()) != 0U) {
            USART1_Log("RW007 reconnect attempt=%u\r\n",
                       (unsigned)reconnect_policy.failures);
            status = join_scanned_access_point();
            if (status != RW_OK || wifi_state != RW_WIFI_STATE_CONNECTED) {
                if (status == RW_OK) status = RW_NOT_READY;
                finalize_join_attempt();
                wifi_state = RW_WIFI_STATE_DISCONNECTED;
                (void)RwLwipNetif_SetConnected(&netif_adapter, 0U);
                USART1_Log("RW007 reconnect failed status=%s\r\n",
                           Rw_StatusName(status));
                (void)schedule_reconnect();
            }
            wake_tick = xTaskGetTickCount();
            disconnected_poll_tick = wake_tick;
        }

        const TickType_t expected = wake_tick + pdMS_TO_TICKS(WIFI_LOG_INTERVAL_MS);
        const TickType_t actual = xTaskGetTickCount();
        if ((int32_t)(actual - expected) >= 0) {
            const uint32_t lateness_ms =
                (uint32_t)(actual - expected) * portTICK_PERIOD_MS;
            RwDhcpLifecycle dhcp_status;
            ip4_addr_t ip_address;
            ip4_addr_t netmask;
            ip4_addr_t gateway;
            char ip_text[16];
            char netmask_text[16];
            char gateway_text[16];

            (void)HAL_IWDG_Refresh(&watchdog);
            RwLwipNetif_GetDhcpStatus(&netif_adapter, &dhcp_status);
            const uint8_t link_is_up =
                RwLwipNetif_IsConnected(&netif_adapter);
#if defined(PHASE6_LCD_ENABLE) && PHASE6_LCD_ENABLE
            AppTasks_UpdateDisplayNetworkState(
                ToDisplayNetworkState(wifi_state, dhcp_status.state,
                                      link_is_up),
                HAL_GetTick());
#endif
            if (link_is_up != last_logged_link_up) {
                USART1_Log("lwIP link %s\r\n",
                           link_is_up != 0U ? "UP" : "DOWN");
                last_logged_link_up = link_is_up;
            }
#if RW007_TCP_TEST_ENABLE
            if (wifi_state != RW_WIFI_STATE_CONNECTED) {
                err_t link_down_result = RwTcpTest_LinkDown();
                if (link_down_result != ERR_OK)
                    USART1_Log("TCP test link-down request err=%d\r\n",
                               (int)link_down_result);
            }
            if (tcp_test_start_attempted == 0U &&
                RwTcpLifecycle_CanStart(
                    wifi_state == RW_WIFI_STATE_CONNECTED,
                    RwLwipNetif_IsConnected(&netif_adapter),
                    dhcp_status.state == RW_DHCP_STATE_BOUND)) {
                tcp_test_start_attempted = 1U;
                err_t tcp_start_result = RwTcpTest_Start();
                USART1_Log("TCP test request=%s port=%u err=%d\r\n",
                           tcp_start_result == ERR_OK ? "QUEUED" : "FAILED",
                           (unsigned)RW007_TCP_TEST_PORT,
                           (int)tcp_start_result);
            }
#endif
            ip4_addr_set_u32(&ip_address, dhcp_status.ipv4);
            ip4_addr_set_u32(&netmask, dhcp_status.netmask);
            ip4_addr_set_u32(&gateway, dhcp_status.gateway);
            (void)ip4addr_ntoa_r(&ip_address, ip_text, sizeof(ip_text));
            (void)ip4addr_ntoa_r(&netmask, netmask_text,
                                 sizeof(netmask_text));
            (void)ip4addr_ntoa_r(&gateway, gateway_text,
                                 sizeof(gateway_text));
            if (dhcp_status.state != last_logged_dhcp_state) {
                if (dhcp_status.state == RW_DHCP_STATE_BOUND)
                    USART1_Log("DHCP BOUND ip=%s\r\n", ip_text);
                else if (dhcp_status.state == RW_DHCP_STATE_ACQUIRING ||
                         dhcp_status.state == RW_DHCP_STATE_REACQUIRING)
                    USART1_Log("DHCP %s\r\n",
                               RwDhcpStateName(dhcp_status.state));
                else if (dhcp_status.state == RW_DHCP_STATE_TIMED_OUT ||
                         dhcp_status.state == RW_DHCP_STATE_START_FAILED)
                    USART1_Log("DHCP %s retry scheduled\r\n",
                               RwDhcpStateName(dhcp_status.state));
                last_logged_dhcp_state = dhcp_status.state;
            }
            USART1_Log("DHCP status wifi=%s lwip_link=%s state=%s ip=%s mask=%s gateway=%s err=%ld\r\n",
                       Rw_WifiStateName(wifi_state),
                       link_is_up != 0U
                           ? "UP" : "DOWN",
                       RwDhcpStateName(dhcp_status.state),
                       ip_text, netmask_text, gateway_text,
                       (long)dhcp_status.error);
            USART1_Log("DHCP headroom worker_hwm_words=%lu tcpip_hwm_words=%lu free_heap_bytes=%lu min_free_heap_bytes=%lu worker_late_ms=%lu\r\n",
                       (unsigned long)uxTaskGetStackHighWaterMark(NULL),
                       (unsigned long)sys_arch_tcpip_stack_high_water_mark(),
                       (unsigned long)xPortGetFreeHeapSize(),
                       (unsigned long)xPortGetMinimumEverFreeHeapSize(),
                       (unsigned long)lateness_ms);
#if RW007_TCP_TEST_ENABLE
            if (tcp_test_start_attempted != 0U) {
                RwTcpTestSnapshot tcp_status;
                RwTcpTest_GetSnapshot(&tcp_status);
                USART1_Log("TCP test state=%s failure=%s tx_bytes=%lu rx_bytes=%lu err=%ld pcb_owned=%u\r\n",
                           RwTcpStateName(tcp_status.state),
                           RwTcpFailureName(tcp_status.failure),
                           (unsigned long)tcp_status.tx_bytes,
                           (unsigned long)tcp_status.rx_bytes,
                           (long)tcp_status.error,
                           (unsigned)tcp_status.pcb_owned);
                if (tcp_test_diagnostics_logged == 0U &&
                    (tcp_status.state == RW_TCP_STATE_COMPLETE ||
                     tcp_status.state == RW_TCP_STATE_FAILED)) {
                    tcp_test_diagnostics_logged = 1U;
                    RwTcpTest_LogDiagnostics();
                }
            }
#endif
            vTaskDelayUntil(&wake_tick, pdMS_TO_TICKS(WIFI_LOG_INTERVAL_MS));
        }
        vTaskDelay(pdMS_TO_TICKS(10U));
    }
}

int main(void)
{
#if !defined(PHASE6_APP_INTEGRATION) || !PHASE6_APP_INTEGRATION
    SemaphoreHandle_t log_mutex;
#endif
    HAL_Init();
    SystemClock_Config();
    USART1_Log_Init();
#if defined(PHASE6_APP_INTEGRATION) && PHASE6_APP_INTEGRATION
    AppTasks_SetResetCause("integrated Wi-Fi profile");
    AppTasks_Create();
#else
    log_mutex = xSemaphoreCreateMutex();
    if (log_mutex == NULL) Error_Handler();
    USART1_Log_SetMutex(log_mutex);
#endif

    if (xTaskCreate(wifi_worker, "wifi-owner", WIFI_WORKER_STACK_WORDS,
                    NULL, WIFI_WORKER_PRIORITY, &worker_handle) != pdPASS)
        Error_Handler();
#if defined(PHASE6_LCD_ENABLE) && PHASE6_LCD_ENABLE
    AppTasks_CreateDisplay();
#endif
    vTaskStartScheduler();
    Error_Handler();
    return 0;
}
