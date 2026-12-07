#include "clock_config.h"
#include "spi2_bus.h"
#include "stm32f4xx_hal.h"
#include "usart1_log.h"
#include "queue.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static QueueHandle_t logs;
static uint32_t dropped;
static uint32_t trace_lost;
static RwTransport transport;
static uint8_t tx[RW_PACKET_SIZE], rx[RW_PACKET_SIZE];
static IWDG_HandleTypeDef watchdog;
#ifndef RW007_SPI_PRESCALER
#define RW007_SPI_PRESCALER SPI_BAUDRATEPRESCALER_64
#endif
#define LOG_LINE_SIZE 160U
#define LOG_QUEUE_LENGTH 12U
#define TRACE_LOG_WAIT_MS 20U
#ifndef RW007_SCAN_DIAGNOSTIC
#define RW007_SCAN_DIAGNOSTIC 0
#endif
static RwWifiState wifi_state = RW_WIFI_STATE_IDENTIFIED;
static RwScanSummary scan_summary;
static uint32_t unknown_callbacks;
static uint32_t scan_diag_logged;
static uint32_t scan_diag_suppressed;

static void report(const char *format, ...)
{
    char line[LOG_LINE_SIZE] = {0};
    va_list args;
    va_start(args, format);
    (void)vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (xQueueSend(logs, line, 0) != pdPASS) ++dropped;
}
static void compact_header(const uint8_t header[RW_HEADER_SIZE], char out[33])
{
    static const char hex[] = "0123456789ABCDEF";
    for (size_t i = 0; i < RW_HEADER_SIZE; ++i) {
        out[2U * i] = hex[header[i] >> 4];
        out[2U * i + 1U] = hex[header[i] & 0x0FU];
    }
    out[32] = '\0';
}
static void trace_line(const char *line)
{
    if (xQueueSend(logs, line, pdMS_TO_TICKS(TRACE_LOG_WAIT_MS)) != pdPASS) {
        ++dropped;
        ++trace_lost;
    }
}
static void format_diag_field(char out[12], uint8_t present, uint32_t value)
{
    if (present != 0U)
        (void)snprintf(out, 12U, "%lu", (unsigned long)value);
    else
        (void)snprintf(out, 12U, "-");
}
static RwDiagnosticReason transport_reason(RwStatus status)
{
    switch (status) {
    case RW_BAD_HEADER: return RW_DIAG_TRANSPORT_HEADER;
    case RW_BAD_SEQUENCE: return RW_DIAG_TRANSPORT_SEQUENCE;
    case RW_BAD_LENGTH:
    case RW_RX_TOO_SMALL: return RW_DIAG_TRANSPORT_LENGTH;
    default: return RW_DIAG_NONE;
    }
}
static void report_scan_rx_diagnostic(RwStatus status,
                                     const RwPacketDiagnostics *diag)
{
    if (status == RW_OK && scan_diag_logged >= 4U) {
        ++scan_diag_suppressed;
        return;
    }
    const RwAttemptTrace *attempt = transport.trace.count != 0U
        ? &transport.trace.attempts[transport.trace.count - 1U] : NULL;
    const uint8_t *header = transport.last_header;
    uint16_t expected_seq = transport.sequence;
    if (attempt != NULL) {
        expected_seq = attempt->sequence;
        if (attempt->phase2_seen != 0U) header = attempt->rx_phase2;
        else if (attempt->phase1_seen != 0U) header = attempt->rx_phase1;
    }
    RwHeaderInspection h = {0};
    (void)Rw_InspectHeader(header, expected_seq, &h);
    RwDiagnosticReason reason = diag != NULL ? diag->reason : RW_DIAG_NONE;
    if (reason == RW_DIAG_NONE) reason = transport_reason(status);
    if (reason == RW_DIAG_NONE && status == RW_TIMEOUT)
        reason = RW_DIAG_SCAN_TIMEOUT;
    char data_len[12], data_type[12], event[12], nested[12], remote[12], extra[12];
    uint8_t fields = diag != NULL ? diag->parsed_fields : 0U;
    format_diag_field(data_len, fields & RW_PACKET_FIELD_DATA_LENGTH,
                      diag != NULL ? diag->data_length : 0U);
    format_diag_field(data_type, fields & RW_PACKET_FIELD_DATA_TYPE,
                      diag != NULL ? diag->data_type : 0U);
    format_diag_field(event, fields & RW_PACKET_FIELD_EVENT_ID,
                      diag != NULL ? diag->event_id : 0U);
    format_diag_field(nested, fields & RW_PACKET_FIELD_VALUE_LENGTH,
                      diag != NULL ? diag->value_length : 0U);
    format_diag_field(remote, fields & RW_PACKET_FIELD_RESULT,
                      diag != NULL ? diag->remote_result : 0U);
    format_diag_field(extra, fields & RW_PACKET_FIELD_SCAN_EXTRA,
                      diag != NULL ? diag->scan_extra_length : 0U);
    char line[LOG_LINE_SIZE];
    (void)snprintf(line, sizeof(line),
        "RW007 scan rx st=%u why=%u rx=%lu ph=%u seq=%u/%u adv=%u ready=%u buf=%u/%u dl=%s ty=%s ev=%s vl=%s rr=%s x=%s",
        (unsigned)status, (unsigned)reason,
        (unsigned long)(diag != NULL ? diag->received_length : 0U),
        (unsigned)h.phase_type, (unsigned)h.sequence, (unsigned)expected_seq,
        (unsigned)h.length, (unsigned)h.ready, (unsigned)h.rx_buffers,
        (unsigned)h.tx_buffers, data_len, data_type, event, nested, remote, extra);
    if (status == RW_OK) ++scan_diag_logged;
    /* Called only after Rw_Exchange releases chip-select and the SPI mutex. */
    trace_line(line);
}
static void report_response_diagnostic(const RwResponseDiagnostics *diag,
                                       RwStatus status, uint16_t submit_seq,
                                       uint16_t response_seq)
{
    if (diag == NULL || diag->length_reason == RW_RESP_LEN_NONE) return;
    char outer[12], type[12], command_id[12], value_length[12], remote[12];
    char line[LOG_LINE_SIZE];
    format_diag_field(outer,
        diag->parsed_fields & RW_RESP_FIELD_OUTER_LENGTH,
        diag->declared_outer_length);
    format_diag_field(type, diag->parsed_fields & RW_RESP_FIELD_TYPE,
                      diag->response_type);
    format_diag_field(command_id, diag->parsed_fields & RW_RESP_FIELD_COMMAND,
                      diag->command_id);
    format_diag_field(value_length,
        diag->parsed_fields & RW_RESP_FIELD_VALUE_LENGTH,
        diag->nested_value_length);
    format_diag_field(remote,
        diag->parsed_fields & RW_RESP_FIELD_REMOTE_RESULT,
        diag->remote_result);
    (void)snprintf(line, sizeof(line),
        "RW007 parse status=%s reason=%u rx=%lu cap=%lu outer=%s type=%s cmd=%s value=%s remote=%s fields=%02X submit_seq=%u response_seq=%u",
        Rw_StatusName(status), (unsigned)diag->length_reason,
        (unsigned long)diag->received_length,
        (unsigned long)diag->destination_capacity, outer, type, command_id,
        value_length, remote, (unsigned)diag->parsed_fields,
        (unsigned)submit_seq, (unsigned)response_seq);
    /* This runs after Rw_Exchange has released CS and the SPI mutex. */
    trace_line(line);
}
static void report_trace(const RwTrace *trace)
{
    /* Called after Rw_Exchange has released every SPI CS and mutex. Keep UART
     * work in the logger task and cap each queue wait at 20 ms. */
    if (trace == NULL || trace->count == 0U) return;
    if (trace->count == 1U && trace->attempts[0].result == RW_OK &&
        trace->overflow == 0U) return;
    for (uint8_t i = 0; i < trace->count; ++i) {
        const RwAttemptTrace *a = &trace->attempts[i];
        char p1tx[33], p1rx[33], p2tx[33], p2rx[33], line[LOG_LINE_SIZE];
        compact_header(a->tx_phase1, p1tx);
        compact_header(a->rx_phase1, p1rx);
        compact_header(a->tx_phase2, p2tx);
        compact_header(a->rx_phase2, p2rx);
        (void)snprintf(line, sizeof(line),
            "RW007 try=%u/%u seq=%u TX1=%s TX2=%s", a->attempt,
            RW_MAX_ATTEMPTS, a->sequence, p1tx, p2tx);
        trace_line(line);
        (void)snprintf(line, sizeof(line),
            "RW007 try=%u seq=%u RX1=%s RX2=%s", a->attempt,
            a->sequence, p1rx, p2rx);
        trace_line(line);
        (void)snprintf(line, sizeof(line),
            "RW007 try=%u result=%s stage=%u HAL=%lu/%lu/%lu IRQ=%lu/%lu/%lu/%lu T=%lu/%lu/%lu/%lu",
            a->attempt, Rw_StatusName(a->result), a->failure_stage,
            (unsigned long)a->hal_phase1, (unsigned long)a->hal_phase2,
            (unsigned long)a->hal_payload, (unsigned long)a->irq_start,
            (unsigned long)a->irq_phase1, (unsigned long)a->irq_irq,
            (unsigned long)a->irq_phase2, (unsigned long)a->tick_start,
            (unsigned long)a->tick_phase1, (unsigned long)a->tick_irq,
            (unsigned long)a->tick_phase2);
        trace_line(line);
    }
    if (trace->overflow != 0U)
        report("RW007 trace overflow=1 retained=%u", trace->count);
}
static void logger(void *arg)
{
    (void)arg;
    char line[LOG_LINE_SIZE];
    for (;;) if (xQueueReceive(logs, line, portMAX_DELAY) == pdPASS)
        USART1_Log("%s", line);
}
static RwStatus process_callback(const RwCallback *callback)
{
    if (callback->kind == RW_CALLBACK_SCAN_AP ||
        callback->kind == RW_CALLBACK_SCAN_DONE) {
        return Rw_ScanSummaryRecord(&scan_summary, callback);
    }

    RwStatus result = Rw_WifiApplyCallback(&wifi_state, callback);
    if (callback->kind == RW_CALLBACK_UNKNOWN) {
        ++unknown_callbacks;
        if (unknown_callbacks == 1U)
            report("RW007 callback unknown id=%lu ignored",
                   (unsigned long)callback->event_id);
        return RW_OK;
    }
    if (result == RW_OK)
        report("RW007 callback=%s state=%s",
               Rw_CallbackName(callback->kind), Rw_WifiStateName(wifi_state));
    return result;
}

static RwStatus command_packet(uint32_t cmd, uint16_t packet_length,
                              uint8_t *value, size_t cap, size_t *len,
                              uint16_t *submit_seq, uint16_t *response_seq)
{
    *submit_seq = 0U;
    *response_seq = 0U;
    if (packet_length < 16U || packet_length > RW_PACKET_SIZE)
        return RW_BAD_LENGTH;
    RwStatus result;
    uint8_t submission_done = 0U;
    uint16_t send_length = packet_length;
    uint32_t start = HAL_GetTick();
    *len = 0;
    do {
        uint16_t received = 0;
        result = Rw_Exchange(&transport, Spi2Bus_Io(), tx, send_length,
                             rx, sizeof(rx), &received);
        uint16_t exchange_seq = transport.sequence;
        if (submission_done == 0U) {
            *submit_seq = exchange_seq;
            submission_done = 1U;
        }
        report_trace(&transport.trace);
        if (result != RW_OK) {
            if (cmd == RW_CMD_SCAN)
                report_scan_rx_diagnostic(result, NULL);
            return result;
        }
        if (received) {
            RwCallback callback;
            RwPacketDiagnostics packet_diag;
            RwStatus callback_result = Rw_ParseCallbackEx(rx, received,
                                                           &callback,
                                                           &packet_diag);
            if (callback_result == RW_OK) {
                if (cmd == RW_CMD_SCAN)
                    report_scan_rx_diagnostic(RW_OK, &packet_diag);
                result = process_callback(&callback);
                if (result != RW_OK) return result;
                send_length = 0U;
                memset(tx, 0, sizeof(tx));
                if (!transport.pending) vTaskDelay(pdMS_TO_TICKS(2));
                continue;
            }
            if (callback_result != RW_UNEXPECTED) {
                if (cmd == RW_CMD_SCAN)
                    report_scan_rx_diagnostic(callback_result, &packet_diag);
                return callback_result;
            }
            /* A response packet is expected for a command. Other documented
             * or unknown packet types are not callbacks and must not be
             * reclassified as malformed callback payloads. */
            if (packet_diag.data_type != 5U) { /* DATA_TYPE_RESP */
                if (cmd == RW_CMD_SCAN)
                    report_scan_rx_diagnostic(RW_UNEXPECTED, &packet_diag);
                return RW_UNEXPECTED;
            }
            RwResponseDiagnostics diag;
            *response_seq = exchange_seq;
            result = Rw_ResponseEx(rx, received, cmd, value, cap, len, &diag);
            report_response_diagnostic(&diag, result, *submit_seq, exchange_seq);
            if (result != RW_UNEXPECTED) return result;
        }
        /* Send each command once. Only read/drain afterward: no ambiguous
         * retransmission or duplicate success after a timeout. */
        send_length = 0;
        memset(tx, 0, sizeof(tx));
        if (!transport.pending) vTaskDelay(pdMS_TO_TICKS(2));
    } while ((uint32_t)(HAL_GetTick() - start) < 2000U);
    return RW_TIMEOUT;
}
static RwStatus command(uint32_t cmd, uint8_t *value, size_t cap, size_t *len,
                        uint16_t *submit_seq, uint16_t *response_seq)
{
    RwStatus result = Rw_Command(tx, cmd);
    if (result != RW_OK) return result;
    return command_packet(cmd, 16U, value, cap, len, submit_seq, response_seq);
}

#if RW007_SCAN_DIAGNOSTIC
static RwStatus run_scan_diagnostic(void)
{
    size_t packet_length = 0U, value_length = 0U;
    uint16_t submit_seq = 0U, response_seq = 0U;
    uint8_t response_value[1] = {0U};
    RwStatus result = Rw_EncodeSetStationMode(tx, sizeof(tx), &packet_length);
    if (result != RW_OK || packet_length > UINT16_MAX) return RW_BAD_LENGTH;
    report("RW007 scan diagnostic: configuring station mode");
    result = command_packet(RW_CMD_SET_MODE, (uint16_t)packet_length,
                            response_value, 0U, &value_length,
                            &submit_seq, &response_seq);
    if (result != RW_OK) return result;
    wifi_state = RW_WIFI_STATE_STATION;
    report("RW007 station mode acknowledged; JOIN disabled");

    Rw_ScanSummaryReset(&scan_summary);
    scan_diag_logged = 0U;
    scan_diag_suppressed = 0U;
    result = Rw_EncodeScan(tx, sizeof(tx), &packet_length);
    if (result != RW_OK || packet_length > UINT16_MAX) return RW_BAD_LENGTH;
    result = command_packet(RW_CMD_SCAN, (uint16_t)packet_length,
                            response_value, 0U, &value_length,
                            &submit_seq, &response_seq);
    if (result != RW_OK) return result;
    report("RW007 scan requested; collecting bounded callbacks");

    uint32_t started = HAL_GetTick();
    /* Continue until SCAN_DONE and any packets already announced by the last
     * phase-4 header have been drained. Do not leave a known queued packet in
     * the module after reporting scan completion. */
    while ((scan_summary.complete == 0U || transport.pending != 0U) &&
           (uint32_t)(HAL_GetTick() - started) < 15000U) {
        if (transport.pending == 0U &&
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(250)) == 0U)
            continue;
        /* The pinned driver immediately schedules another empty read while
         * slave_tx_buf is nonzero. Drain only that advertised, 4-bit queue;
         * the outer 15-second deadline bounds repeated batches. */
        uint8_t budget = transport.pending != 0U
            ? Rw_ScanDrainBudget(transport.pending)
            : RW007_SCAN_DRAIN_MAX_PER_BURST;
        if (budget == 0U) {
            const RwPacketDiagnostics diag = {
                .reason = RW_DIAG_PENDING_DRAIN_LIMIT
            };
            report_scan_rx_diagnostic(RW_BAD_PACKET, &diag);
            return RW_BAD_PACKET;
        }
        for (uint8_t drained = 0U; drained < budget; ++drained) {
            uint16_t received = 0U;
            result = Rw_Exchange(&transport, Spi2Bus_Io(), tx, 0U,
                                 rx, sizeof(rx), &received);
            report_trace(&transport.trace);
            if (result == RW_TIMEOUT || result == RW_NOT_READY) break;
            if (result != RW_OK) {
                report_scan_rx_diagnostic(result, NULL);
                return result;
            }
            if (received != 0U) {
                RwCallback callback;
                RwPacketDiagnostics packet_diag;
                result = Rw_ParseCallbackEx(rx, received, &callback,
                                           &packet_diag);
                if (result != RW_OK) {
                    report_scan_rx_diagnostic(result, &packet_diag);
                    return result;
                }
                report_scan_rx_diagnostic(RW_OK, &packet_diag);
                result = process_callback(&callback);
                if (result != RW_OK) {
                    report_scan_rx_diagnostic(result, &packet_diag);
                    return result;
                }
            }
            if (transport.pending == 0U) break;
        }
    }
    if (scan_summary.complete == 0U || transport.pending != 0U) {
        report_scan_rx_diagnostic(RW_TIMEOUT, NULL);
        return RW_TIMEOUT;
    }
    report("RW007 scan complete aps=%u overflow=%u unknown=%lu diag=%lu suppressed=%lu",
           (unsigned)scan_summary.ap_count, (unsigned)scan_summary.overflow,
           (unsigned long)unknown_callbacks, (unsigned long)scan_diag_logged,
           (unsigned long)scan_diag_suppressed);
    return RW_OK;
}
#endif
static void worker(void *arg)
{
    (void)arg;
    /* Nominal 8 s at 32 kHz LSI; tolerance-dependent, not measured.
     * Fed by this worker, never by the log task or ISR. */
    watchdog.Instance = IWDG;
    watchdog.Init.Prescaler = IWDG_PRESCALER_64;
    watchdog.Init.Reload = 3999;
    if (HAL_IWDG_Init(&watchdog) != HAL_OK) Error_Handler();
#if RW007_SCAN_DIAGNOSTIC
    report("RW007 Stage 1: fixed-SPI assumption; identification + read-only scan; JOIN disabled");
#else
    report("RW007 Stage 1: fixed-SPI firmware 2.x assumption; identification only");
#endif
    report("RW007 reset-assert PG11=%u IRQ=%lu", Spi2Bus_Pg11(), (unsigned long)Spi2Bus_IrqCount());
    RwStatus result = Spi2Bus_InitAndReset(xTaskGetCurrentTaskHandle());
    report("RW007 reset=%s ready=%u SPI2=%lu Hz", Rw_StatusName(result),
           Spi2Bus_ReadyLevel(), (unsigned long)Spi2Bus_ClockHz());
    uint32_t cr1=Spi2Bus_Cr1();
    unsigned br=(unsigned)((cr1>>3)&7U);
    report("SPI2 PCLK1=%lu CR1=0x%04lX BR=%u divisor=/%u CPOL=%u CPHA=%u order=%s duplex=%s",
        (unsigned long)Spi2Bus_Pclk1Hz(),(unsigned long)cr1,br,
        (unsigned)Rw_SpiDivisorFromBr((uint8_t)br), (unsigned)((cr1>>1)&1U),
        (unsigned)(cr1&1U),((cr1>>7)&1U)?"LSB":"MSB",
        ((cr1&(1U<<15))==0U && (cr1&(1U<<10))==0U)?"2LINE":"OTHER");
    const uint32_t commands[] = {RW_CMD_INIT, RW_CMD_SN, RW_CMD_VERSION, RW_CMD_MAC};
    for (unsigned i = 0; i < 4 && result == RW_OK; ++i) {
        /* Opaque response bytes; GET_SN has a 32-byte evidence-based maximum.
         * No terminator is needed because this value is never treated as text. */
        uint8_t value[RW_CMD_SN_MAX_VALUE_SIZE] = {0};
        size_t n = 0;
        uint16_t submit_seq = 0U, response_seq = 0U;
        const size_t caps[] = {0U, RW_CMD_SN_MAX_VALUE_SIZE,
                               RW_CMD_VERSION_MAX_VALUE_SIZE, 8U};
        (void)HAL_IWDG_Refresh(&watchdog);
        unsigned pg_before = Spi2Bus_Pg11();
        if (i == 0U) report("RW007 reset-release/ready PG11=%u IRQ=%lu", pg_before, (unsigned long)Spi2Bus_IrqCount());
        result = command(commands[i], value, caps[i], &n,
                         &submit_seq, &response_seq);
        unsigned pg_after = Spi2Bus_Pg11();
        uint32_t irq_after = Spi2Bus_IrqCount();
        if (i == 0U) report("RW007 first-spi-after result=%s stage=%u seq=%u HAL=%u PG11=%u IRQ=%lu",Rw_StatusName(result),transport.stage,transport.sequence,Spi2Bus_LastHalStatus(),pg_after,(unsigned long)irq_after);
        /* GET_SN is kept as opaque bytes and checked by the parser's length
         * contract; never assume a terminator or print the identifier. */
        if (result == RW_OK && i == 1U && n == 0U)
            result = RW_BAD_PACKET;
        if (result == RW_OK && i == 2U && !Rw_VersionTextValid(value, n))
            result = RW_BAD_PACKET;
        if (result == RW_OK && i == 3) {
            unsigned any = 0, all_ff = 1;
            for (unsigned j = 0; j < 6; ++j) { any |= value[j]; all_ff &= value[j] == 255; }
            if ((n != 6 && n != 8) || !any || all_ff || (value[0] & 1U))
                result = RW_BAD_PACKET;
        }
        report("RW007 cmd=%lu result=%s bytes=%u stage=%u submit_seq=%u response_seq=%u IRQ=%lu lastIRQtick=%lu",
               (unsigned long)commands[i], Rw_StatusName(result), (unsigned)n,
               transport.stage, (unsigned)submit_seq, (unsigned)response_seq,
               (unsigned long)Spi2Bus_IrqCount(),
               (unsigned long)Spi2Bus_IrqLastTick());
        if (result == RW_OK && (i == 1 || i == 2))
            report("RW007 %s validated bytes=%u", i == 1 ? "SN" : "version",
                   (unsigned)n);
        if (result == RW_OK && i == 3)
            report("RW007 MAC validated bytes=%u", (unsigned)n);
    }
#if RW007_SCAN_DIAGNOSTIC
    if (result == RW_OK) {
        wifi_state = RW_WIFI_STATE_IDENTIFIED;
        result = run_scan_diagnostic();
    }
#endif
    if (result != RW_OK) {
        wifi_state = RW_WIFI_STATE_FAULT;
        const uint8_t *h = transport.last_header;
        report("RW007 last RX header=%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
            h[0],h[1],h[2],h[3],h[4],h[5],h[6],h[7],h[8],h[9],h[10],h[11],h[12],h[13],h[14],h[15]);
    }
    for (;;) {
        (void)HAL_IWDG_Refresh(&watchdog);
        report("RW007 state=%s error=%s ready=%u IRQ=%lu lastIRQtick=%lu heap=%u min=%u HWM=%u dropped=%lu trace_lost=%lu trace_overflow=%u",
            Rw_WifiStateName(wifi_state), Rw_StatusName(result),
            Spi2Bus_ReadyLevel(), (unsigned long)Spi2Bus_IrqCount(), (unsigned long)Spi2Bus_IrqLastTick(),
            (unsigned)xPortGetFreeHeapSize(), (unsigned)xPortGetMinimumEverFreeHeapSize(),
            (unsigned)uxTaskGetStackHighWaterMark(NULL), (unsigned long)dropped,
            (unsigned long)trace_lost, (unsigned)transport.trace.overflow);
        HAL_GPIO_TogglePin(GPIOF, GPIO_PIN_12);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
void vApplicationMallocFailedHook(void) { Error_Handler(); }
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task; (void)name; Error_Handler();
}
int main(void)
{
    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
    HAL_Init(); SystemClock_Config(); USART1_Log_Init();
    USART1_Log("RT-Spark RW007 identification PoC | reset=0x%08lX", (unsigned long)RCC->CSR);
    __HAL_RCC_CLEAR_RESET_FLAGS();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    GPIO_InitTypeDef led = {0};
    led.Pin = GPIO_PIN_12; led.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_12, GPIO_PIN_SET);
    HAL_GPIO_Init(GPIOF, &led);
    logs = xQueueCreate(LOG_QUEUE_LENGTH, LOG_LINE_SIZE);
    if (!logs || xTaskCreate(logger, "wifi-log", 512, NULL, 1, NULL) != pdPASS ||
        xTaskCreate(worker, "rw007", 768, NULL, 2, NULL) != pdPASS) Error_Handler();
    vTaskStartScheduler();
    Error_Handler();
    return 0;
}
