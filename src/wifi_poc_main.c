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
#ifndef RW007_JOIN_DIAGNOSTIC
#define RW007_JOIN_DIAGNOSTIC 0
#endif
#ifndef RW007_RX_CENSUS_DIAGNOSTIC
#define RW007_RX_CENSUS_DIAGNOSTIC 0
#endif
#ifndef RW007_ARP_DIAGNOSTIC
#define RW007_ARP_DIAGNOSTIC 0
#endif
#ifndef RW007_ARP_ZERO_SENDER_PROBE
#define RW007_ARP_ZERO_SENDER_PROBE 0
#endif
#if RW007_ARP_ZERO_SENDER_PROBE != 0 && RW007_ARP_ZERO_SENDER_PROBE != 1
#error "RW007_ARP_ZERO_SENDER_PROBE must be 0 or 1"
#endif
#if RW007_RX_CENSUS_DIAGNOSTIC && !RW007_JOIN_DIAGNOSTIC
#error "RX census diagnostic requires the existing JOIN/association path"
#endif
#if RW007_ARP_DIAGNOSTIC && !RW007_JOIN_DIAGNOSTIC
#error "ARP diagnostic requires the existing JOIN/association path"
#endif
#if RW007_ARP_DIAGNOSTIC
#include "rw007_arp_diag_config.h"
#if !defined(RW007_ARP_GATEWAY_IPV4)
#error "ARP diagnostic requires the ignored local gateway IPv4 setting"
#endif
#ifndef RW007_ARP_DIAG_CONFIGURED
#define RW007_ARP_DIAG_CONFIGURED 0U
#endif
#if !RW007_ARP_ZERO_SENDER_PROBE && !defined(RW007_ARP_LOCAL_IPV4)
#error "Configured-address ARP mode requires the ignored local IPv4 setting"
#endif
#endif
#if RW007_JOIN_DIAGNOSTIC && defined(__has_include)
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
#define RW007_JOIN_TIMEOUT_MS 15000UL
static RwWifiState wifi_state = RW_WIFI_STATE_IDENTIFIED;
static RwScanSummary scan_summary;
static uint32_t unknown_callbacks;
static uint32_t scan_diag_logged;
static uint32_t scan_diag_suppressed;
static uint32_t station_frames_ignored;
static uint32_t station_frame_bytes_ignored;
static uint32_t station_runt_frames_ignored;
static uint32_t station_padded_frames_ignored;
static uint8_t join_attempted;
#if RW007_RX_CENSUS_DIAGNOSTIC
#define RW007_RX_CENSUS_WINDOW_MS 60000UL
#define RW007_RX_CENSUS_MAX_EXCHANGES 4096U
static RwRxCensus rx_census;
static uint8_t rx_census_active;
static uint32_t rx_census_exchanges;
#endif
#if RW007_ARP_DIAGNOSTIC
#define RW007_ARP_MAX_RX_EXCHANGES 32U
#if !RW007_ARP_ZERO_SENDER_PROBE
static const uint8_t arp_local_ipv4[4] = RW007_ARP_LOCAL_IPV4;
#endif
static const uint8_t arp_gateway_ipv4[4] = RW007_ARP_GATEWAY_IPV4;
static RwArpProbe arp_probe;
static uint8_t station_mac[6];
static uint8_t station_mac_valid;
static uint32_t arp_rx_frames;
static uint32_t arp_rx_packets;
static uint32_t arp_rx_malformed;
static uint32_t arp_rx_exchanges;
static uint32_t arp_reply_tick;
static uint16_t arp_last_frame_length;
static uint16_t arp_last_ethertype;
static RwStatus arp_last_rx_status;
#endif
#if RW007_JOIN_DIAGNOSTIC
static RwCallbackTrace callback_trace;
static uint8_t callback_trace_logged[RW_CALLBACK_TRACE_CAPACITY];
static uint32_t callback_log_queue_drops;
static RwCallbackPhase callback_phase = RW_CALLBACK_PHASE_OTHER;
static RwPostDisconnectObservation post_disconnect_observation;
static RwJoinAttempt join_attempt;
static uint8_t ignore_pending_callbacks;
#endif

static BaseType_t report(const char *format, ...)
{
    char line[LOG_LINE_SIZE] = {0};
    va_list args;
    va_start(args, format);
    (void)vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    BaseType_t sent = xQueueSend(logs, line, 0);
    if (sent != pdPASS) ++dropped;
    return sent;
}
#if RW007_JOIN_DIAGNOSTIC
static void flush_callback_trace(void)
{
    for (uint8_t i = 0U; i < callback_trace.count; ++i) {
        if (callback_trace_logged[i] != 0U) continue;
        char line[LOG_LINE_SIZE];
        if (Rw_FormatCallbackTrace(line, sizeof(line),
                                   &callback_trace.records[i]) != RW_OK) {
            callback_trace_logged[i] = 1U;
            report("RW007 callback trace format error seq=%lu",
                   (unsigned long)callback_trace.records[i].sequence);
            continue;
        }
        if (report("%s", line) == pdPASS) {
            callback_trace_logged[i] = 1U;
        } else {
            ++callback_log_queue_drops;
            return;
        }
    }
}

static void capture_callback(const RwCallback *callback,
                             RwWifiState state_before,
                             RwWifiState state_after,
                             RwStatus apply_status,
                             RwCallbackDecision decision)
{
#if RW007_RX_CENSUS_DIAGNOSTIC
    if (rx_census_active != 0U) return;
#endif
    RwStatus stored = Rw_CallbackTraceAppendForAttempt(&callback_trace,
        callback, callback_phase, state_before, state_after, apply_status,
        decision, join_attempt.attempt_id, NULL);
    if (stored == RW_OK) {
        flush_callback_trace();
    } else {
        /* The fixed trace is full. Preserve a count even if this immediate
         * line cannot enter the shared logger queue. */
        flush_callback_trace();
        RwCallbackTraceRecord overflow_record = {0};
        overflow_record.sequence = callback_trace.next_sequence;
        overflow_record.event_id = callback->event_id;
        overflow_record.remote_result = callback->remote_result;
        overflow_record.value_length = callback->value_length;
        overflow_record.kind = callback->kind;
        overflow_record.state_before = state_before;
        overflow_record.state_after = state_after;
        overflow_record.apply_status = apply_status;
        overflow_record.phase = callback_phase;
        overflow_record.decision = decision;
        overflow_record.attempt_id = join_attempt.attempt_id;
        char line[LOG_LINE_SIZE];
        if (Rw_FormatCallbackTrace(line, sizeof(line), &overflow_record) != RW_OK ||
            report("%s", line) != pdPASS)
            ++callback_log_queue_drops;
    }
}
#endif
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
#if RW007_RX_CENSUS_DIAGNOSTIC
static void report_trace(const RwTrace *trace);
static RwStatus process_rx_packet(const uint8_t *packet, size_t length,
                                  uint8_t *handled, uint8_t *is_callback,
                                  RwPacketDiagnostics *diagnostics);

static void report_rx_census_line(const char *format, ...)
{
    char line[LOG_LINE_SIZE] = {0};
    va_list args;
    va_start(args, format);
    (void)vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    /* Called only after an exchange has released CS and the SPI mutex. */
    if (xQueueSend(logs, line, pdMS_TO_TICKS(100U)) != pdPASS) ++dropped;
}

static RwStatus rx_census_empty_exchange(uint16_t *received,
                                         uint32_t *irq_before,
                                         uint32_t *irq_after)
{
    if (received == NULL || irq_before == NULL || irq_after == NULL)
        return RW_BAD_LENGTH;
    *received = 0U;
    *irq_before = Spi2Bus_IrqCount();
    RwStatus result = Rw_Exchange(&transport, Spi2Bus_Io(), tx, 0U,
                                  rx, sizeof(rx), received);
    *irq_after = Spi2Bus_IrqCount();
    Rw_RxCensusRecordExchange(&rx_census, *irq_before, *irq_after, *received);
    ++rx_census_exchanges;
    report_trace(&transport.trace);
    return result;
}

static RwStatus rx_census_process_packet(uint16_t received)
{
    if (received == 0U) return RW_OK;
    uint8_t handled = 0U, is_callback = 0U;
    RwPacketDiagnostics packet_diag;
    RwStatus result = process_rx_packet(rx, received, &handled, &is_callback,
                                        &packet_diag);
    (void)is_callback;
    if (result == RW_OK && handled == 0U) return RW_UNEXPECTED;
    return result;
}
#endif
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
#if RW007_JOIN_DIAGNOSTIC
    if (ignore_pending_callbacks != 0U) return RW_OK;
    if (callback_phase == RW_CALLBACK_PHASE_POST_DISCONNECT)
        Rw_PostDisconnectObservationRecordCallback(
            &post_disconnect_observation);
#endif
    if (callback->kind == RW_CALLBACK_SCAN_AP ||
        callback->kind == RW_CALLBACK_SCAN_DONE) {
#if RW007_JOIN_DIAGNOSTIC
        RwWifiState previous_state = wifi_state;
#endif
        RwStatus result = Rw_ScanSummaryRecord(&scan_summary, callback);
#if RW007_JOIN_DIAGNOSTIC
        if (callback_phase == RW_CALLBACK_PHASE_POST_DISCONNECT)
            capture_callback(callback, previous_state, wifi_state, result,
                result == RW_OK ? RW_CALLBACK_DECISION_ACCEPTED
                                : RW_CALLBACK_DECISION_REJECTED);
#endif
        return result;
    }

    RwWifiState previous_state = wifi_state;
#if RW007_JOIN_DIAGNOSTIC
    RwCallbackDecision decision = RW_CALLBACK_DECISION_IGNORED;
    RwStatus result = Rw_JoinAttemptApply(&join_attempt, &wifi_state,
        callback, HAL_GetTick(), &decision);
#else
    RwStatus result = Rw_WifiApplyCallback(&wifi_state, callback);
#endif
    if (callback->kind == RW_CALLBACK_UNKNOWN) {
        ++unknown_callbacks;
#if RW007_JOIN_DIAGNOSTIC
        capture_callback(callback, previous_state, wifi_state, result, decision);
#else
        if (unknown_callbacks == 1U)
            report("RW007 callback unknown id=%lu ignored",
                   (unsigned long)callback->event_id);
#endif
        return RW_OK;
    }
#if RW007_JOIN_DIAGNOSTIC
    capture_callback(callback, previous_state, wifi_state, result, decision);
#else
    /* The pinned dispatcher forwards station events with NULL event data and
     * does not interpret resp.result. Report it numerically; never call it a
     * decoded disconnect reason. Rejected ordering is logged too. */
    report("RW007 callback=%s event=%lu remote_result=%lu value_len=%lu apply=%s prev=%s state=%s",
           Rw_CallbackName(callback->kind),
           (unsigned long)callback->event_id,
           (unsigned long)callback->remote_result,
           (unsigned long)callback->value_length, Rw_StatusName(result),
           Rw_WifiStateName(previous_state), Rw_WifiStateName(wifi_state));
#endif
#if RW007_JOIN_DIAGNOSTIC
    /* A validated connect failure is a state outcome, not a malformed
     * command packet. Keep draining so the JOIN response can still arrive. */
    if (result == RW_REMOTE_ERROR) return RW_OK;
#endif
    return result;
}

static RwStatus process_rx_packet(const uint8_t *packet, size_t length,
                                  uint8_t *handled, uint8_t *is_callback,
                                  RwPacketDiagnostics *diagnostics)
{
    if (handled == NULL || is_callback == NULL) return RW_BAD_LENGTH;
    *handled = 0U;
    *is_callback = 0U;
    if (diagnostics != NULL) memset(diagnostics, 0, sizeof(*diagnostics));

#if RW007_RX_CENSUS_DIAGNOSTIC
    if (rx_census_active != 0U) {
        uint8_t frame_usable = 0U;
        RwStatus census_status = Rw_RxCensusObserve(&rx_census, packet,
                                                     length, &frame_usable);
        if (census_status == RW_OK) {
            *handled = 1U;
            /* The census has validated the complete envelope and padding.
             * Count both usable frames and runt frames that it dropped. */
            size_t frame_length = (size_t)packet[0] |
                ((size_t)packet[1] << 8) |
                ((size_t)packet[2] << 16) |
                ((size_t)packet[3] << 24);
            if (station_frames_ignored != UINT32_MAX) ++station_frames_ignored;
            if (UINT32_MAX - station_frame_bytes_ignored < frame_length)
                station_frame_bytes_ignored = UINT32_MAX;
            else
                station_frame_bytes_ignored += (uint32_t)frame_length;
            if (frame_usable == 0U && station_runt_frames_ignored != UINT32_MAX)
                ++station_runt_frames_ignored;
            if (length > RW_STA_ETH_ENVELOPE_SIZE + frame_length &&
                station_padded_frames_ignored != UINT32_MAX)
                ++station_padded_frames_ignored;
            return RW_OK;
        }
        if (census_status != RW_UNEXPECTED) return census_status;
    }
#endif

    size_t frame_length = 0U;
    RwStatus result = Rw_ParseStationEthernet(packet, length, &frame_length);
    if (result == RW_OK) {
        if (station_frames_ignored != UINT32_MAX) ++station_frames_ignored;
        if (UINT32_MAX - station_frame_bytes_ignored < frame_length)
            station_frame_bytes_ignored = UINT32_MAX;
        else
            station_frame_bytes_ignored += (uint32_t)frame_length;
        if (frame_length < RW_STA_ETH_MIN_WIRE_FRAME_NO_FCS_SIZE &&
            station_runt_frames_ignored != UINT32_MAX)
            ++station_runt_frames_ignored;
        const size_t exact_length = RW_STA_ETH_ENVELOPE_SIZE + frame_length;
        if (length > exact_length && station_padded_frames_ignored != UINT32_MAX)
            ++station_padded_frames_ignored;
#if RW007_ARP_DIAGNOSTIC
        if (arp_probe.wait_active != 0U) {
            uint8_t matched = 0U;
            uint16_t arp_frame_length = 0U, arp_ethertype = 0U;
#if RW007_ARP_ZERO_SENDER_PROBE
            RwStatus arp_status = Rw_MatchArpProbeReplyPacket(packet, length,
                station_mac, arp_gateway_ipv4, &matched, &arp_frame_length,
                &arp_ethertype);
#else
            RwStatus arp_status = Rw_MatchArpReplyPacket(packet, length,
                station_mac, arp_local_ipv4, arp_gateway_ipv4, &matched,
                &arp_frame_length,
                &arp_ethertype);
#endif
            if (arp_rx_frames != UINT32_MAX) ++arp_rx_frames;
            arp_last_frame_length = arp_frame_length;
            arp_last_ethertype = arp_ethertype;
            if (arp_status != RW_OK && arp_status != RW_UNEXPECTED) {
                if (arp_rx_malformed != UINT32_MAX) ++arp_rx_malformed;
            } else if (arp_status == RW_OK && matched != 0U) {
                arp_reply_tick = HAL_GetTick();
                Rw_ArpProbeRecordMatch(&arp_probe);
            }
        }
#endif
        *handled = 1U;
        return RW_OK;
    }
    if (result != RW_UNEXPECTED) return result;

    RwCallback callback;
    result = Rw_ParseCallbackEx(packet, length, &callback, diagnostics);
    if (result != RW_OK) return result;
    *handled = 1U;
    *is_callback = 1U;
#if RW007_RX_CENSUS_DIAGNOSTIC
    if (rx_census_active != 0U)
        Rw_RxCensusRecordCallback(&rx_census, callback.event_id);
#endif
    return process_callback(&callback);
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
            uint8_t handled = 0U, is_callback = 0U;
            RwPacketDiagnostics packet_diag;
            RwStatus packet_result = process_rx_packet(rx, received, &handled,
                                                        &is_callback,
                                                        &packet_diag);
            if (handled != 0U) {
                if (cmd == RW_CMD_SCAN && is_callback != 0U)
                    report_scan_rx_diagnostic(packet_result, &packet_diag);
                if (packet_result != RW_OK) return packet_result;
                send_length = 0U;
                Rw_SecureClear(tx, sizeof(tx));
                if (!transport.pending) vTaskDelay(pdMS_TO_TICKS(2));
                continue;
            }
            if (packet_result != RW_UNEXPECTED) {
                if (cmd == RW_CMD_SCAN)
                    report_scan_rx_diagnostic(packet_result, &packet_diag);
                return packet_result;
            }
            /* A response packet is expected for a command. Other documented
             * or unknown packet types are not callbacks and must not be
             * reclassified as malformed callback payloads. */
            if (packet_diag.data_type != RW_DATA_TYPE_RESPONSE) {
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
        Rw_SecureClear(tx, sizeof(tx));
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

#if RW007_SCAN_DIAGNOSTIC || RW007_JOIN_DIAGNOSTIC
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
#if RW007_JOIN_DIAGNOSTIC
    report("RW007 station mode acknowledged; JOIN awaits local opt-in config");
#else
    report("RW007 station mode acknowledged; JOIN disabled");
#endif

    Rw_ScanSummaryReset(&scan_summary);
    scan_diag_logged = 0U;
    scan_diag_suppressed = 0U;
    station_frames_ignored = 0U;
    station_frame_bytes_ignored = 0U;
    station_runt_frames_ignored = 0U;
    station_padded_frames_ignored = 0U;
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
                uint8_t handled = 0U, is_callback = 0U;
                RwPacketDiagnostics packet_diag;
                result = process_rx_packet(rx, received, &handled,
                                           &is_callback, &packet_diag);
                if (is_callback != 0U || handled == 0U) {
                    report_scan_rx_diagnostic(result, &packet_diag);
                }
                if (result != RW_OK) {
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
           (unsigned long)unknown_callbacks,
           (unsigned long)scan_diag_logged,
           (unsigned long)scan_diag_suppressed);
    report("RW007 RX ignored=%lu bytes=%lu runts=%lu padded=%lu",
           (unsigned long)station_frames_ignored,
           (unsigned long)station_frame_bytes_ignored,
           (unsigned long)station_runt_frames_ignored,
           (unsigned long)station_padded_frames_ignored);
    return RW_OK;
}
#endif

#if RW007_JOIN_DIAGNOSTIC
static void report_join_status(RwStatus status)
{
    char line[LOG_LINE_SIZE];
    if (Rw_FormatJoinStatus(line, sizeof(line), wifi_state, status) == RW_OK)
        report("%s", line);
}

static void observe_after_disconnect(void)
{
    Rw_PostDisconnectObservationBegin(&post_disconnect_observation,
                                      HAL_GetTick());
    callback_phase = RW_CALLBACK_PHASE_POST_DISCONNECT;
    report("RW007 POST_DISCONNECT begin window_ms=%u max_exchanges=%u",
           RW007_POST_DISCONNECT_WINDOW_MS,
           RW007_POST_DISCONNECT_MAX_EXCHANGES);

    uint8_t stop_on_transport_error = 0U;
    while (Rw_PostDisconnectObservationActive(&post_disconnect_observation,
                                               HAL_GetTick()) != 0U) {
        uint32_t elapsed = (uint32_t)(HAL_GetTick() -
            post_disconnect_observation.start_tick);
        uint32_t remaining = RW007_POST_DISCONNECT_WINDOW_MS - elapsed;
        uint32_t wait_ms = remaining < 250U ? remaining : 250U;

        if (transport.pending == 0U &&
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms)) == 0U) {
            (void)HAL_IWDG_Refresh(&watchdog);
            continue;
        }

        uint8_t budget = transport.pending != 0U
            ? Rw_ScanDrainBudget(transport.pending) : 1U;
        if (budget == 0U) {
            Rw_PostDisconnectObservationRecordTransportError(
                &post_disconnect_observation);
            stop_on_transport_error = 1U;
            break;
        }

        for (uint8_t i = 0U; i < budget; ++i) {
            if (Rw_PostDisconnectObservationActive(
                    &post_disconnect_observation, HAL_GetTick()) == 0U)
                break;
            if (Rw_PostDisconnectObservationRecordExchange(
                    &post_disconnect_observation) == 0U)
                break;

            uint16_t received = 0U;
            RwStatus result = Rw_Exchange(&transport, Spi2Bus_Io(), tx, 0U,
                                         rx, sizeof(rx), &received);
            report_trace(&transport.trace);
            if (result == RW_TIMEOUT || result == RW_NOT_READY) break;
            if (result != RW_OK) {
                Rw_PostDisconnectObservationRecordTransportError(
                    &post_disconnect_observation);
                stop_on_transport_error = 1U;
                break;
            }

            if (received != 0U) {
                uint8_t handled = 0U, is_callback = 0U;
                RwPacketDiagnostics packet_diag;
                result = process_rx_packet(rx, received, &handled,
                                           &is_callback, &packet_diag);
                if (is_callback == 0U &&
                    (handled == 0U || result != RW_OK)) {
                    Rw_PostDisconnectObservationRecordMalformed(
                        &post_disconnect_observation);
                    report("RW007 POST_DISCONNECT parse=%s handled=%u",
                           Rw_StatusName(result), (unsigned)handled);
                }
                /* A parsed callback may be rejected by the unchanged state
                 * machine because this diagnostic intentionally keeps the
                 * state DISCONNECTED. The trace records it; observation
                 * continues without promoting the state. */
            }
            if (transport.pending == 0U) break;
        }
        (void)HAL_IWDG_Refresh(&watchdog);
        if (stop_on_transport_error != 0U) break;
    }

    uint32_t elapsed = (uint32_t)(HAL_GetTick() -
        post_disconnect_observation.start_tick);
    uint8_t poll_limit = post_disconnect_observation.exchanges >=
                         RW007_POST_DISCONNECT_MAX_EXCHANGES &&
                         elapsed < RW007_POST_DISCONNECT_WINDOW_MS;
    flush_callback_trace();
    report("RW007 POST_DISCONNECT status=%s ev=%u bad=%u io=%u polls=%u ms=%lu cap=%u cb_seq=%lu trace=%u ov=%lu drop=%lu",
        Rw_PostDisconnectObservationStatus(&post_disconnect_observation),
        (unsigned)post_disconnect_observation.callbacks,
        (unsigned)post_disconnect_observation.malformed_packets,
        (unsigned)post_disconnect_observation.transport_errors,
        (unsigned)post_disconnect_observation.exchanges,
        (unsigned long)elapsed, (unsigned)poll_limit,
        (unsigned long)callback_trace.next_sequence,
        (unsigned)callback_trace.count,
        (unsigned long)callback_trace.overflow,
        (unsigned long)callback_log_queue_drops);
}

static void report_ap_selection(RwApSelectionStatus reason,
                                const uint8_t *ssid,
                                size_t ssid_length)
{
    const RwAccessPoint *candidate = NULL;
    uint8_t matches = 0U;
    if (ssid != NULL && ssid_length != 0U &&
        scan_summary.ap_count <= RW_WIFI_SCAN_MAX_APS) {
        for (size_t i = 0U; i < scan_summary.ap_count; ++i) {
            const RwAccessPoint *ap = &scan_summary.aps[i];
            if (ap->ssid_length == ssid_length &&
                memcmp(ap->ssid, ssid, ssid_length) == 0) {
                if (matches == 0U) candidate = ap;
                ++matches;
            }
        }
    }
    if (matches != 1U) candidate = NULL;

    char line[LOG_LINE_SIZE];
    if (Rw_FormatApSelectionDiagnostic(line, sizeof(line), reason,
                                       matches, candidate) == RW_OK) {
        report("%s", line);
    } else {
        report("RW007 JOIN AP selection=%s diagnostic=FORMAT_ERROR",
               Rw_ApSelectionStatusName(reason));
    }
}

#if RW007_LOCAL_CREDENTIALS_PRESENT && RW007_JOIN_ENABLE
static RwStatus drain_pending_before_join(void)
{
    if (transport.pending == 0U) return RW_OK;
    uint8_t budget = Rw_ScanDrainBudget(transport.pending);
    if (budget == 0U) return RW_BAD_PACKET;

    RwStatus result = RW_OK;
    uint8_t drained = 0U;
    ignore_pending_callbacks = 1U;
    while (transport.pending != 0U && drained < budget) {
        uint16_t received = 0U;
        result = Rw_Exchange(&transport, Spi2Bus_Io(), tx, 0U,
                             rx, sizeof(rx), &received);
        report_trace(&transport.trace);
        if (result == RW_TIMEOUT || result == RW_NOT_READY) break;
        if (result != RW_OK) break;
        ++drained;

        if (received != 0U) {
            uint8_t handled = 0U, is_callback = 0U;
            RwPacketDiagnostics packet_diag;
            result = process_rx_packet(rx, received, &handled, &is_callback,
                                       &packet_diag);
            (void)is_callback;
            if (handled == 0U || result != RW_OK) {
                if (result == RW_OK) result = RW_UNEXPECTED;
                break;
            }
        }
    }
    ignore_pending_callbacks = 0U;
    if (result != RW_OK) return result;
    return transport.pending == 0U ? RW_OK : RW_BAD_PACKET;
}

static void report_join_timeout(void)
{
    if (join_attempt.has_disconnect_after_ack != 0U) {
        report("RW007 JOIN state=FAULT status=TIMEOUT attempt=%lu provisional=%lu first_ms=%lu stale=%lu",
            (unsigned long)join_attempt.attempt_id,
            (unsigned long)join_attempt.provisional_disconnects,
            (unsigned long)join_attempt.first_disconnect_after_ack_ms,
            (unsigned long)join_attempt.stale_events);
    } else {
        report("RW007 JOIN state=FAULT status=TIMEOUT attempt=%lu provisional=%lu first_ms=NA stale=%lu",
            (unsigned long)join_attempt.attempt_id,
            (unsigned long)join_attempt.provisional_disconnects,
            (unsigned long)join_attempt.stale_events);
    }
}

static RwStatus wait_for_association(void)
{
    for (;;) {
        if (wifi_state == RW_WIFI_STATE_CONNECTED) {
            report_join_status(RW_OK);
            return RW_OK;
        }
        if (wifi_state == RW_WIFI_STATE_DISCONNECTED) {
            Rw_JoinAttemptClose(&join_attempt);
            report_join_status(RW_REMOTE_ERROR);
            if (join_attempt.connected != 0U) observe_after_disconnect();
            return RW_REMOTE_ERROR;
        }
        if (wifi_state == RW_WIFI_STATE_FAULT) {
            Rw_JoinAttemptClose(&join_attempt);
            report_join_status(RW_REMOTE_ERROR);
            return RW_REMOTE_ERROR;
        }
        uint32_t now_tick = HAL_GetTick();
        if (Rw_JoinAttemptExpired(&join_attempt, now_tick) != 0U) {
            Rw_WifiAssociationTimeout(&wifi_state);
            Rw_JoinAttemptClose(&join_attempt);
            report_join_timeout();
            return RW_TIMEOUT;
        }

        uint32_t elapsed = (uint32_t)(now_tick - join_attempt.start_tick);
        uint32_t remaining = join_attempt.timeout_ms - elapsed;
        uint32_t wait_ms = remaining < 250U ? remaining : 250U;
        if (transport.pending == 0U &&
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms)) == 0U) {
            (void)HAL_IWDG_Refresh(&watchdog);
            continue;
        }
        uint8_t budget = transport.pending != 0U
            ? Rw_ScanDrainBudget(transport.pending) : 1U;
        if (budget == 0U) {
            wifi_state = RW_WIFI_STATE_FAULT;
            Rw_JoinAttemptClose(&join_attempt);
            report_join_status(RW_BAD_PACKET);
            return RW_BAD_PACKET;
        }
        for (uint8_t i = 0U; i < budget; ++i) {
            uint16_t received = 0U;
            RwStatus result = Rw_Exchange(&transport, Spi2Bus_Io(), tx, 0U,
                                         rx, sizeof(rx), &received);
            report_trace(&transport.trace);
            if (result == RW_TIMEOUT || result == RW_NOT_READY) break;
            if (result != RW_OK) {
                wifi_state = RW_WIFI_STATE_FAULT;
                Rw_JoinAttemptClose(&join_attempt);
                report_join_status(result);
                return result;
            }
            if (received != 0U) {
                uint8_t handled = 0U, is_callback = 0U;
                RwPacketDiagnostics packet_diag;
                result = process_rx_packet(rx, received, &handled,
                                           &is_callback, &packet_diag);
                (void)is_callback;
                if (handled == 0U || result != RW_OK) {
                    wifi_state = RW_WIFI_STATE_FAULT;
                    Rw_JoinAttemptClose(&join_attempt);
                    report_join_status(result == RW_OK ? RW_UNEXPECTED : result);
                    return result == RW_OK ? RW_UNEXPECTED : result;
                }
                if (wifi_state == RW_WIFI_STATE_CONNECTED) {
                    report_join_status(RW_OK);
                    return RW_OK;
                }
                if (wifi_state == RW_WIFI_STATE_DISCONNECTED) {
                    Rw_JoinAttemptClose(&join_attempt);
                    report_join_status(RW_REMOTE_ERROR);
                    if (join_attempt.connected != 0U)
                        observe_after_disconnect();
                    return RW_REMOTE_ERROR;
                }
                if (wifi_state == RW_WIFI_STATE_FAULT) {
                    Rw_JoinAttemptClose(&join_attempt);
                    report_join_status(RW_REMOTE_ERROR);
                    return RW_REMOTE_ERROR;
                }
            }
            if (transport.pending == 0U) break;
        }
        (void)HAL_IWDG_Refresh(&watchdog);
    }
}
#endif

static RwStatus run_join_diagnostic(void)
{
    RwStatus claim = Rw_ClaimJoinAttempt(&join_attempted, wifi_state);
    if (claim != RW_OK) return claim;
#if RW007_LOCAL_CREDENTIALS_PRESENT && RW007_JOIN_ENABLE
    uint8_t target_ssid[] = RW007_TARGET_SSID;
    uint8_t target_password[] = RW007_TARGET_PASSWORD;
    RwAccessPoint selected = {0};
    size_t ssid_length = sizeof(target_ssid) - 1U;
    size_t password_length = sizeof(target_password) - 1U;
    RwApSelectionStatus selection = Rw_SelectAccessPoint(
        &scan_summary, target_ssid, ssid_length, &selected);
    RwStatus result = RW_BAD_PACKET;
    if (selection != RW_AP_SELECT_OK) {
        report_ap_selection(selection, target_ssid, ssid_length);
        goto cleanup_credentials;
    }
    /* Keep the scanned band visible for diagnostics; JOIN encoding applies
     * the upstream's fixed 2.4 GHz request band. */
    report_ap_selection(RW_AP_SELECT_OK, target_ssid, ssid_length);
    size_t packet_length = 0U;
    result = Rw_EncodeJoin(tx, sizeof(tx), selected.ssid,
                           selected.ssid_length, selected.bssid,
                           selected.security, (uint8_t)selected.channel,
                           target_password, password_length, &packet_length);
    Rw_SecureClear(target_ssid, sizeof(target_ssid));
    Rw_SecureClear(target_password, sizeof(target_password));
    Rw_SecureClear(&selected, sizeof(selected));
    if (result != RW_OK || packet_length > UINT16_MAX) {
        if (result == RW_OK) result = RW_BAD_LENGTH;
        report_join_status(result);
        goto cleanup_credentials;
    }

    size_t response_length = 0U;
    uint16_t submit_sequence = 0U, response_sequence = 0U;
    result = drain_pending_before_join();
    if (result != RW_OK) {
        report_join_status(result);
        goto cleanup_credentials;
    }
    result = Rw_WifiBeginAssociation(&wifi_state);
    if (result != RW_OK) {
        wifi_state = RW_WIFI_STATE_FAULT;
        report_join_status(result);
        goto cleanup_credentials;
    }
    result = Rw_JoinAttemptBegin(&join_attempt, (uint32_t)join_attempted,
                                 RW007_JOIN_TIMEOUT_MS);
    if (result != RW_OK) {
        wifi_state = RW_WIFI_STATE_FAULT;
        Rw_JoinAttemptClose(&join_attempt);
        report_join_status(result);
        goto cleanup_credentials;
    }
    callback_phase = RW_CALLBACK_PHASE_JOIN_SUBMISSION;
    result = command_packet(RW_CMD_JOIN, (uint16_t)packet_length, NULL, 0U,
                            &response_length, &submit_sequence,
                            &response_sequence);
    /* tx contains the serialized password until the response arrives. */
    Rw_SecureClear(tx, sizeof(tx));
    RwStatus ack_result = Rw_JoinAttemptAck(&join_attempt, &wifi_state,
                                             result, HAL_GetTick());
    if (result != RW_OK) {
        report_join_status(result);
        goto cleanup_credentials;
    }
    if (ack_result != RW_OK) {
        result = ack_result;
        wifi_state = RW_WIFI_STATE_FAULT;
        Rw_JoinAttemptClose(&join_attempt);
        report_join_status(result);
        goto cleanup_credentials;
    }
    report("RW007 JOIN ack=OK attempt=%lu submit_seq=%u response_seq=%u",
           (unsigned long)join_attempt.attempt_id,
           (unsigned)submit_sequence, (unsigned)response_sequence);
    if (wifi_state == RW_WIFI_STATE_CONNECTED) {
        result = RW_OK;
        report_join_status(RW_OK);
        goto cleanup_credentials;
    }
    if (wifi_state == RW_WIFI_STATE_FAULT) {
        result = RW_REMOTE_ERROR;
        Rw_JoinAttemptClose(&join_attempt);
        report_join_status(result);
        goto cleanup_credentials;
    }
    report_join_status(RW_OK); /* ACK alone remains ASSOCIATING. */
    callback_phase = RW_CALLBACK_PHASE_ASSOCIATION_WAIT;
    result = wait_for_association();

cleanup_credentials:
    callback_phase = RW_CALLBACK_PHASE_OTHER;
    flush_callback_trace();
    if (wifi_state != RW_WIFI_STATE_CONNECTED)
        Rw_JoinAttemptClose(&join_attempt);
    Rw_SecureClear(target_ssid, sizeof(target_ssid));
    Rw_SecureClear(target_password, sizeof(target_password));
    Rw_SecureClear(&selected, sizeof(selected));
    Rw_SecureClear(tx, sizeof(tx));
    return result;
#else
    report("RW007 JOIN skipped: local credentials missing or JOIN disabled");
    return RW_OK;
#endif
}

static void service_associated_link(void)
{
    if (wifi_state != RW_WIFI_STATE_CONNECTED) return;
    callback_phase = RW_CALLBACK_PHASE_ASSOCIATED_SERVICE;
    if (transport.pending == 0U &&
        ulTaskNotifyTake(pdTRUE, 0U) == 0U) return;
    uint8_t budget = transport.pending != 0U
        ? Rw_ScanDrainBudget(transport.pending) : 1U;
    if (budget == 0U) {
        wifi_state = RW_WIFI_STATE_FAULT;
        Rw_JoinAttemptClose(&join_attempt);
        report_join_status(RW_BAD_PACKET);
        return;
    }
    for (uint8_t i = 0U; i < budget; ++i) {
        uint16_t received = 0U;
        RwStatus result = Rw_Exchange(&transport, Spi2Bus_Io(), tx, 0U,
                                     rx, sizeof(rx), &received);
        report_trace(&transport.trace);
        if (result == RW_TIMEOUT || result == RW_NOT_READY) return;
        if (result != RW_OK) {
            wifi_state = RW_WIFI_STATE_FAULT;
            Rw_JoinAttemptClose(&join_attempt);
            report_join_status(result);
            return;
        }
        if (received != 0U) {
            uint8_t handled = 0U, is_callback = 0U;
            RwPacketDiagnostics packet_diag;
            result = process_rx_packet(rx, received, &handled, &is_callback,
                                       &packet_diag);
            (void)is_callback;
            if (handled == 0U || result != RW_OK) {
                wifi_state = RW_WIFI_STATE_FAULT;
                Rw_JoinAttemptClose(&join_attempt);
                report_join_status(result == RW_OK ? RW_UNEXPECTED : result);
                return;
            }
            if (wifi_state != RW_WIFI_STATE_CONNECTED) {
                if (wifi_state == RW_WIFI_STATE_DISCONNECTED &&
                    join_attempt.connected != 0U) {
                    Rw_JoinAttemptClose(&join_attempt);
                    report_join_status(RW_REMOTE_ERROR);
                    observe_after_disconnect();
                } else {
                    Rw_JoinAttemptClose(&join_attempt);
                    report_join_status(RW_REMOTE_ERROR);
                }
                return;
            }
        }
        if (transport.pending == 0U) return;
    }
}

#if RW007_RX_CENSUS_DIAGNOSTIC
static void report_rx_census(const char *status, uint32_t elapsed_ms)
{
    report_rx_census_line("RW007 RX census status=%s ms=%lu x=%lu cb=%lu c1=%lu c2=%lu c3=%lu co=%lu",
        status, (unsigned long)elapsed_ms,
        (unsigned long)rx_census_exchanges,
        (unsigned long)rx_census.callback_events_total,
        (unsigned long)rx_census.callback_event_1,
        (unsigned long)rx_census.callback_event_2,
        (unsigned long)rx_census.callback_event_3,
        (unsigned long)rx_census.callback_event_other);
    report_rx_census_line("RW007 RX frames=%lu runts=%lu mod4=%lu len42=%lu len60=%lu",
        (unsigned long)rx_census.ethernet_frames,
        (unsigned long)rx_census.runt_frames,
        (unsigned long)rx_census.non_multiple_of_four_frame_lengths,
        (unsigned long)rx_census.frames_exactly_42_bytes,
        (unsigned long)rx_census.frames_exactly_60_bytes);
    report_rx_census_line("RW007 RX packets_without_irq=%lu",
        (unsigned long)rx_census.rx_packets_without_irq);
    report_rx_census_line("RW007 RX ARP=%lu under60=%lu min=%u max=%u",
        (unsigned long)rx_census.arp_frames,
        (unsigned long)rx_census.arp_frames_under_60_bytes,
        (unsigned)rx_census.minimum_arp_frame_length,
        (unsigned)rx_census.maximum_arp_frame_length);
    report_rx_census_line("RW007 RX range=%s min=%u max=%u bytes=%lu padded=%lu pad_bytes=%lu badpad=%lu",
        rx_census.has_frame != 0U ? "valid" : "none",
        (unsigned)rx_census.minimum_frame_length,
        (unsigned)rx_census.maximum_frame_length,
        (unsigned long)rx_census.total_frame_bytes,
        (unsigned long)rx_census.padded_frames,
        (unsigned long)rx_census.padding_bytes,
        (unsigned long)rx_census.padding_inconsistencies);
    report_rx_census_line("RW007 RX oversize frame=%lu packet=%lu first=%u rx=%lu adv=%lu",
        (unsigned long)rx_census.oversized_frames,
        (unsigned long)rx_census.oversized_packets,
        (unsigned)rx_census.first_bad_reason,
        (unsigned long)rx_census.first_bad_rx_length,
        (unsigned long)rx_census.first_bad_advertised_length);
    report_rx_census_line("RW007 RX census bins 0-63=%lu 64-127=%lu 128-255=%lu 256-511=%lu 512-1023=%lu 1024-1520=%lu",
        (unsigned long)rx_census.frame_length_bins[0],
        (unsigned long)rx_census.frame_length_bins[1],
        (unsigned long)rx_census.frame_length_bins[2],
        (unsigned long)rx_census.frame_length_bins[3],
        (unsigned long)rx_census.frame_length_bins[4],
        (unsigned long)rx_census.frame_length_bins[5]);
    for (uint8_t i = 0U; i < rx_census.ethertype_count; ++i) {
        report_rx_census_line("RW007 RX census ethertype=0x%04X frames=%lu",
            (unsigned)rx_census.ethertypes[i].ethertype,
            (unsigned long)rx_census.ethertypes[i].count);
    }
    if (rx_census.untracked_ethertype_frames != 0U)
        report_rx_census_line("RW007 RX census untracked_ethertype_frames=%lu",
            (unsigned long)rx_census.untracked_ethertype_frames);
}

static RwStatus run_rx_census_diagnostic(void)
{
    if (wifi_state != RW_WIFI_STATE_CONNECTED) {
        report("RW007 RX census skipped status=NOT_ASSOCIATED");
        return RW_OK;
    }

    Rw_RxCensusReset(&rx_census);
    rx_census_active = 1U;
    rx_census_exchanges = 0U;
    uint32_t started = HAL_GetTick();
    const char *summary_status = "COMPLETE";
    RwStatus result = RW_OK;

    const uint32_t entry_irq = Spi2Bus_IrqCount();
    const uint32_t entry_last_irq_tick = Spi2Bus_IrqLastTick();
    const unsigned entry_pg11 = Spi2Bus_Pg11();
    const uint8_t entry_pending = transport.pending;
    report_rx_census_line("RW007 RX census entry tick=%lu PG11=%u IRQ=%lu last_irq_tick=%lu pending=%u",
        (unsigned long)started, entry_pg11, (unsigned long)entry_irq,
        (unsigned long)entry_last_irq_tick, (unsigned)entry_pending);

    /* One receive-only probe starts independently of the IRQ/pending gate.
     * Rw_Exchange retains its existing three-attempt and timeout bounds. */
    if (Rw_RxCensusClaimEntryProbe(&rx_census) == 0U) {
        result = RW_BAD_PACKET;
    } else if (rx_census_exchanges < RW007_RX_CENSUS_MAX_EXCHANGES) {
        uint16_t received = 0U;
        uint32_t irq_before = 0U, irq_after = 0U;
        result = rx_census_empty_exchange(&received, &irq_before, &irq_after);
        report_rx_census_line("RW007 RX census probe status=%s rx=%u IRQ=%lu/%lu PG11=%u pending=%u",
            Rw_StatusName(result), (unsigned)received,
            (unsigned long)irq_before, (unsigned long)irq_after,
            Spi2Bus_Pg11(), (unsigned)transport.pending);
        if (result == RW_TIMEOUT || result == RW_NOT_READY) {
            result = RW_OK;
        } else if (result == RW_OK) {
            result = rx_census_process_packet(received);
        }
    } else {
        result = RW_BAD_PACKET;
    }
    if (result != RW_OK) {
        summary_status = Rw_StatusName(result);
        wifi_state = RW_WIFI_STATE_FAULT;
        Rw_JoinAttemptClose(&join_attempt);
    }

    while (result == RW_OK &&
           (uint32_t)(HAL_GetTick() - started) <
               RW007_RX_CENSUS_WINDOW_MS) {
        (void)HAL_IWDG_Refresh(&watchdog);
        if (wifi_state != RW_WIFI_STATE_CONNECTED) {
            summary_status = "LINK_STATE_CHANGED";
            break;
        }
        if (transport.pending == 0U &&
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(250U)) == 0U)
            continue;

        uint8_t budget = transport.pending != 0U
            ? Rw_ScanDrainBudget(transport.pending) : 1U;
        if (budget == 0U) {
            result = RW_BAD_PACKET;
            summary_status = "PENDING_LIMIT";
            break;
        }
        for (uint8_t i = 0U; i < budget; ++i) {
            if ((uint32_t)(HAL_GetTick() - started) >=
                RW007_RX_CENSUS_WINDOW_MS) break;
            if (rx_census_exchanges >= RW007_RX_CENSUS_MAX_EXCHANGES) {
                summary_status = "EXCHANGE_LIMIT";
                break;
            }
            uint16_t received = 0U;
            uint32_t irq_before = 0U, irq_after = 0U;
            result = rx_census_empty_exchange(&received, &irq_before,
                                               &irq_after);
            if (result == RW_TIMEOUT || result == RW_NOT_READY) {
                result = RW_OK;
                break;
            }
            if (result != RW_OK) {
                summary_status = Rw_StatusName(result);
                wifi_state = RW_WIFI_STATE_FAULT;
                Rw_JoinAttemptClose(&join_attempt);
                break;
            }
            result = rx_census_process_packet(received);
            if (result != RW_OK) {
                summary_status = Rw_StatusName(result);
                wifi_state = RW_WIFI_STATE_FAULT;
                Rw_JoinAttemptClose(&join_attempt);
                break;
            }
            if (wifi_state != RW_WIFI_STATE_CONNECTED) {
                summary_status = "LINK_STATE_CHANGED";
                break;
            }
            if (transport.pending == 0U) break;
        }
        if (result != RW_OK || wifi_state != RW_WIFI_STATE_CONNECTED ||
            strcmp(summary_status, "EXCHANGE_LIMIT") == 0)
            break;
        /* Leave CPU time for the logger and other ready tasks during bursts. */
        if (transport.pending != 0U) vTaskDelay(1U);
    }

    rx_census_active = 0U;
    callback_phase = RW_CALLBACK_PHASE_OTHER;
    report_rx_census(summary_status,
                     (uint32_t)(HAL_GetTick() - started));
    report_rx_census_line("RW007 RX census exit tick=%lu PG11=%u IRQ=%lu last_irq_tick=%lu pending=%u",
        (unsigned long)HAL_GetTick(), Spi2Bus_Pg11(),
        (unsigned long)Spi2Bus_IrqCount(),
        (unsigned long)Spi2Bus_IrqLastTick(), (unsigned)transport.pending);
    return result;
}
#endif
#if RW007_ARP_DIAGNOSTIC
static RwStatus arp_receive_exchange(uint16_t *received)
{
    if (received == NULL) return RW_BAD_LENGTH;
    *received = 0U;
    if (arp_rx_exchanges >= RW007_ARP_MAX_RX_EXCHANGES)
        return RW_TIMEOUT;
    ++arp_rx_exchanges;
    RwStatus result = Rw_Exchange(&transport, Spi2Bus_Io(), tx, 0U,
                                  rx, sizeof(rx), received);
    report_trace(&transport.trace);
    return result;
}

static void arp_consume_received(uint16_t received)
{
    if (received == 0U) return;
    if (arp_rx_packets != UINT32_MAX) ++arp_rx_packets;
    uint8_t handled = 0U, is_callback = 0U;
    RwPacketDiagnostics packet_diag;
    RwStatus result = process_rx_packet(rx, received, &handled, &is_callback,
                                        &packet_diag);
    (void)is_callback;
    arp_last_rx_status = result;
    if ((result != RW_OK || handled == 0U) &&
        arp_rx_malformed != UINT32_MAX)
        ++arp_rx_malformed;
}

static RwStatus arp_preflight_receive_and_drain(uint8_t *rx_buffers)
{
    if (rx_buffers == NULL) return RW_BAD_LENGTH;
    *rx_buffers = 0U;
    uint8_t drained = 0U;
    for (;;) {
        uint16_t received = 0U;
        RwStatus result = arp_receive_exchange(&received);
        if (result != RW_OK) return result;
        arp_consume_received(received);
        if (wifi_state != RW_WIFI_STATE_CONNECTED) return RW_REMOTE_ERROR;
        if (transport.pending == 0U) break;

        uint8_t budget = Rw_ScanDrainBudget(transport.pending);
        if (budget == 0U || budget > RW007_SCAN_DRAIN_MAX_PER_BURST ||
            drained >= RW007_SCAN_DRAIN_MAX_PER_BURST)
            return RW_NOT_READY;
        uint8_t burst = budget;
        if (burst > RW007_SCAN_DRAIN_MAX_PER_BURST - drained)
            burst = (uint8_t)(RW007_SCAN_DRAIN_MAX_PER_BURST - drained);
        for (uint8_t i = 0U; i < burst; ++i) {
            if (transport.pending == 0U) break;
            result = arp_receive_exchange(&received);
            if (result != RW_OK) return result;
            ++drained;
            arp_consume_received(received);
            if (wifi_state != RW_WIFI_STATE_CONNECTED) return RW_REMOTE_ERROR;
        }
        if (transport.pending != 0U &&
            drained >= RW007_SCAN_DRAIN_MAX_PER_BURST)
            return RW_NOT_READY;
    }
    return Rw_StationPreflightHeader(transport.last_header,
                                     transport.sequence, rx_buffers);
}

static void report_arp_preflight_header(void)
{
    RwHeaderInspection inspection = {0};
    char raw_header[33];
    compact_header(transport.last_header, raw_header);
    RwStatus inspect_status = Rw_InspectHeader(transport.last_header,
        transport.sequence, &inspection);
    if (inspect_status != RW_OK) {
        report("RW007 ARP hdr=%s inspect=%s", raw_header,
               Rw_StatusName(inspect_status));
        return;
    }
    report("RW007 ARP hdr=%s valid=%s ph=%u seq=%u/%u SRDY=%u rx=%u tx=%u",
        raw_header, Rw_StatusName(inspection.phase4_status),
        (unsigned)inspection.phase_type, (unsigned)inspection.sequence,
        (unsigned)transport.sequence, (unsigned)inspection.ready,
        (unsigned)inspection.rx_buffers, (unsigned)inspection.tx_buffers);
}

static void run_arp_tx_diagnostic(void)
{
#if !RW007_ARP_ZERO_SENDER_PROBE
    if (RW007_ARP_DIAG_CONFIGURED == 0U) {
        report("RW007 ARP status=CONFIG_REQUIRED TX=NOT_SENT");
        return;
    }
#endif
    /* The shared transport TX array previously held command packets. Clear
     * the full transfer span before building the short ARP packet so any
     * rounded/full-duplex clocks beyond its 68-byte envelope send zeros. */
    Rw_SecureClear(tx, sizeof(tx));
    if (wifi_state != RW_WIFI_STATE_CONNECTED) {
        report("RW007 ARP status=NOT_ASSOCIATED TX=NOT_SENT");
        return;
    }
    if (station_mac_valid == 0U) {
        report("RW007 ARP status=NO_VALID_STATION_MAC TX=NOT_SENT");
        return;
    }

    uint8_t frame[RW_ARP_MIN_ETHERNET_FRAME_LENGTH];
    size_t frame_length = 0U, packet_length = 0U;
#if RW007_ARP_ZERO_SENDER_PROBE
    RwStatus result = Rw_BuildArpProbe(frame, sizeof(frame), station_mac,
        arp_gateway_ipv4, &frame_length);
#else
    RwStatus result = Rw_BuildArpRequest(frame, sizeof(frame), station_mac,
        arp_local_ipv4, arp_gateway_ipv4, &frame_length);
#endif
    if (result != RW_OK) {
        Rw_SecureClear(frame, sizeof(frame));
#if RW007_ARP_ZERO_SENDER_PROBE
        report("RW007 ARP status=INVALID_TARGET_CONFIG TX=NOT_SENT code=%s",
#else
        report("RW007 ARP status=INVALID_LOCAL_CONFIG TX=NOT_SENT code=%s",
#endif
               Rw_StatusName(result));
        return;
    }
    arp_rx_frames = 0U;
    arp_rx_packets = 0U;
    arp_rx_malformed = 0U;
    arp_rx_exchanges = 0U;
    arp_reply_tick = 0U;
    arp_last_frame_length = 0U;
    arp_last_ethertype = 0U;
    arp_last_rx_status = RW_OK;

    /* The empty preflight validates phase 4 and drains pending packets.
     * The actual nonempty transfer checks SRDY against its own phase-4 header. */
    uint8_t rx_buffers = 0U;
    result = arp_preflight_receive_and_drain(&rx_buffers);
    report("RW007 ARP preflight=%s rxbuf=%u pending=%u PG11=%u IRQ=%lu",
        Rw_StatusName(result), (unsigned)rx_buffers,
        (unsigned)transport.pending, Spi2Bus_Pg11(),
        (unsigned long)Spi2Bus_IrqCount());
    if (result != RW_OK) {
        if (result == RW_NOT_READY) report_arp_preflight_header();
        Rw_SecureClear(frame, sizeof(frame));
        Rw_SecureClear(tx, sizeof(tx));
        report("RW007 ARP TX=NOT_SENT reason=%s", Rw_StatusName(result));
        return;
    }
    result = Rw_ArpProbeClaim(&arp_probe);
    if (result != RW_OK) {
        Rw_SecureClear(frame, sizeof(frame));
        Rw_SecureClear(tx, sizeof(tx));
        report("RW007 ARP TX=NOT_SENT reason=ALREADY_ATTEMPTED");
        return;
    }

    result = Rw_ArpProbeStartWait(&arp_probe, HAL_GetTick());
    if (result != RW_OK) {
        Rw_SecureClear(frame, sizeof(frame));
        Rw_SecureClear(tx, sizeof(tx));
        report("RW007 ARP TX=NOT_SENT reason=STATE_ERROR");
        return;
    }

    /* Encode only after preflight has finished. Receive-only exchanges use
     * the same full-duplex SPI clocks, so tx remains all-zero until this
     * point and cannot accidentally clock out the queued ARP frame. */
    result = Rw_EncodeStationEthernet(tx, sizeof(tx), frame, frame_length,
                                     &packet_length);
    Rw_SecureClear(frame, sizeof(frame));
    if (result != RW_OK) {
        Rw_ArpProbeStopWait(&arp_probe);
        Rw_SecureClear(tx, sizeof(tx));
        report("RW007 ARP status=ENCODE_ERROR TX=NOT_SENT code=%s",
               Rw_StatusName(result));
        return;
    }

    if (arp_rx_exchanges < RW007_ARP_MAX_RX_EXCHANGES)
        ++arp_rx_exchanges;
    uint16_t received = 0U;
    result = Rw_Exchange(&transport, Spi2Bus_Io(), tx,
                         (uint16_t)packet_length, rx, sizeof(rx), &received);
    report_trace(&transport.trace);
    Rw_SecureClear(tx, sizeof(tx));
#if RW007_ARP_ZERO_SENDER_PROBE
    report("RW007 ARP TX=%s mode=ZERO_SENDER_PROBE frame=%u bytes=%u ether=0x0806 rxbuf=%u",
#else
    report("RW007 ARP TX=%s frame=%u bytes=%u ether=0x0806 rxbuf=%u",
#endif
        result == RW_OK ? "OK" : Rw_StatusName(result),
        (unsigned)frame_length, (unsigned)packet_length,
        (unsigned)rx_buffers);
    if (result != RW_OK) {
        Rw_ArpProbeStopWait(&arp_probe);
        report("RW007 ARP RX=NOT_WAITED validation=NOT_RUN");
        report("RW007 ARP result=TX_%s elapsed_ms=%lu",
            Rw_StatusName(result),
            (unsigned long)(HAL_GetTick() - arp_probe.start_tick));
        return;
    }
    arp_consume_received(received);

    /* Match the pinned driver's one bounded empty read after a successful
     * exchange. Later reads are driven by IRQ/pending state, not blind polls. */
    if (arp_probe.reply_matched == 0U &&
        wifi_state == RW_WIFI_STATE_CONNECTED &&
        Rw_ArpProbeExpired(&arp_probe, HAL_GetTick(),
                           RW_ARP_REPLY_TIMEOUT_MS) == 0U &&
        arp_rx_exchanges < RW007_ARP_MAX_RX_EXCHANGES) {
        uint16_t extra_received = 0U;
        RwStatus extra = arp_receive_exchange(&extra_received);
        if (extra == RW_OK) arp_consume_received(extra_received);
        else if (extra != RW_TIMEOUT && extra != RW_NOT_READY &&
                 arp_rx_malformed != UINT32_MAX)
            ++arp_rx_malformed;
    }

    while (arp_probe.reply_matched == 0U &&
           wifi_state == RW_WIFI_STATE_CONNECTED &&
           Rw_ArpProbeExpired(&arp_probe, HAL_GetTick(),
                              RW_ARP_REPLY_TIMEOUT_MS) == 0U &&
           arp_rx_exchanges < RW007_ARP_MAX_RX_EXCHANGES) {
        (void)HAL_IWDG_Refresh(&watchdog);
        uint32_t elapsed = (uint32_t)(HAL_GetTick() - arp_probe.start_tick);
        uint32_t remaining = RW_ARP_REPLY_TIMEOUT_MS - elapsed;
        uint32_t wait_ms = remaining < 250U ? remaining : 250U;
        if (transport.pending == 0U &&
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms)) == 0U)
            continue;

        uint8_t budget = transport.pending != 0U
            ? Rw_ScanDrainBudget(transport.pending) : 1U;
        if (budget == 0U) break;
        for (uint8_t i = 0U; i < budget; ++i) {
            if (Rw_ArpProbeExpired(&arp_probe, HAL_GetTick(),
                                   RW_ARP_REPLY_TIMEOUT_MS) != 0U ||
                arp_rx_exchanges >= RW007_ARP_MAX_RX_EXCHANGES)
                break;
            uint16_t next_received = 0U;
            RwStatus rx_result = arp_receive_exchange(&next_received);
            if (rx_result == RW_OK) arp_consume_received(next_received);
            else if (rx_result != RW_TIMEOUT && rx_result != RW_NOT_READY &&
                     arp_rx_malformed != UINT32_MAX)
                ++arp_rx_malformed;
            if (wifi_state != RW_WIFI_STATE_CONNECTED ||
                arp_probe.reply_matched != 0U || transport.pending == 0U)
                break;
        }
    }

    uint32_t elapsed_ms = (uint32_t)(HAL_GetTick() - arp_probe.start_tick);
    const char *validation = arp_probe.reply_matched != 0U ? "MATCH" :
        (arp_rx_frames != 0U ? "NO_MATCH" : "NO_REPLY_FRAME");
    const char *rx_status = arp_rx_packets == 0U ? "NO_PACKET" :
        Rw_StatusName(arp_last_rx_status);
    report("RW007 ARP RX=%s validation=%s packets=%lu frames=%lu malformed=%lu",
        rx_status, validation, (unsigned long)arp_rx_packets,
        (unsigned long)arp_rx_frames, (unsigned long)arp_rx_malformed);
    if (arp_probe.reply_matched != 0U) {
        elapsed_ms = (uint32_t)(arp_reply_tick - arp_probe.start_tick);
        report("RW007 ARP result=MATCHING_REPLY elapsed_ms=%lu rx=%lu malformed=%lu exchanges=%lu frame=%u ether=0x%04X",
            (unsigned long)elapsed_ms, (unsigned long)arp_rx_frames,
            (unsigned long)arp_rx_malformed, (unsigned long)arp_rx_exchanges,
            (unsigned)arp_last_frame_length, (unsigned)arp_last_ethertype);
    } else if (wifi_state != RW_WIFI_STATE_CONNECTED) {
        report("RW007 ARP result=LINK_LOST elapsed_ms=%lu rx=%lu malformed=%lu exchanges=%lu",
            (unsigned long)elapsed_ms, (unsigned long)arp_rx_frames,
            (unsigned long)arp_rx_malformed, (unsigned long)arp_rx_exchanges);
    } else if (arp_rx_exchanges >= RW007_ARP_MAX_RX_EXCHANGES) {
        report("RW007 ARP result=EXCHANGE_LIMIT elapsed_ms=%lu rx=%lu malformed=%lu exchanges=%lu",
            (unsigned long)elapsed_ms, (unsigned long)arp_rx_frames,
            (unsigned long)arp_rx_malformed, (unsigned long)arp_rx_exchanges);
    } else {
        report("RW007 ARP result=TIMEOUT elapsed_ms=%lu rx=%lu malformed=%lu exchanges=%lu last_frame=%u ether=0x%04X",
            (unsigned long)elapsed_ms, (unsigned long)arp_rx_frames,
            (unsigned long)arp_rx_malformed, (unsigned long)arp_rx_exchanges,
            (unsigned)arp_last_frame_length, (unsigned)arp_last_ethertype);
    }
    Rw_ArpProbeStopWait(&arp_probe);
}
#endif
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
#if RW007_JOIN_DIAGNOSTIC
    report("RW007 Stage 1: identification + scan + one opt-in JOIN; IP networking disabled");
#if RW007_ARP_DIAGNOSTIC
    report("RW007 ARP diagnostic: one opt-in gateway request; no DHCP/TCP");
#endif
#elif RW007_SCAN_DIAGNOSTIC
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
#if RW007_ARP_DIAGNOSTIC
            if (result == RW_OK) {
                /* MAC_GET is the station interface MAC in the pinned driver.
                 * The eight-byte wire union has six address bytes plus two
                 * padding bytes; only the validated first six are retained. */
                memcpy(station_mac, value, sizeof(station_mac));
                station_mac_valid = 1U;
            }
#endif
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
#if RW007_SCAN_DIAGNOSTIC || RW007_JOIN_DIAGNOSTIC
    if (result == RW_OK) {
        wifi_state = RW_WIFI_STATE_IDENTIFIED;
        result = run_scan_diagnostic();
    }
#if RW007_JOIN_DIAGNOSTIC
    if (result == RW_OK) result = run_join_diagnostic();
#endif
#if RW007_RX_CENSUS_DIAGNOSTIC
    if (result == RW_OK) result = run_rx_census_diagnostic();
#endif
#if RW007_ARP_DIAGNOSTIC
    if (result == RW_OK) run_arp_tx_diagnostic();
#endif
#endif
    if (result != RW_OK) {
        wifi_state = RW_WIFI_STATE_FAULT;
        const uint8_t *h = transport.last_header;
        report("RW007 last RX header=%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
            h[0],h[1],h[2],h[3],h[4],h[5],h[6],h[7],h[8],h[9],h[10],h[11],h[12],h[13],h[14],h[15]);
    }
    for (;;) {
        (void)HAL_IWDG_Refresh(&watchdog);
#if RW007_JOIN_DIAGNOSTIC
        flush_callback_trace();
        report("RW007 state=%s error=%s ready=%u IRQ=%lu lastIRQtick=%lu heap=%u min=%u HWM=%u dropped=%lu cb_seq=%lu cb_trace=%u cb_overflow=%lu cb_log_drop=%lu trace_lost=%lu trace_overflow=%u",
            Rw_WifiStateName(wifi_state), Rw_StatusName(result),
            Spi2Bus_ReadyLevel(), (unsigned long)Spi2Bus_IrqCount(),
            (unsigned long)Spi2Bus_IrqLastTick(),
            (unsigned)xPortGetFreeHeapSize(),
            (unsigned)xPortGetMinimumEverFreeHeapSize(),
            (unsigned)uxTaskGetStackHighWaterMark(NULL), (unsigned long)dropped,
            (unsigned long)callback_trace.next_sequence,
            (unsigned)callback_trace.count,
            (unsigned long)callback_trace.overflow,
            (unsigned long)callback_log_queue_drops,
            (unsigned long)trace_lost, (unsigned)transport.trace.overflow);
#else
        report("RW007 state=%s error=%s ready=%u IRQ=%lu lastIRQtick=%lu heap=%u min=%u HWM=%u dropped=%lu trace_lost=%lu trace_overflow=%u",
            Rw_WifiStateName(wifi_state), Rw_StatusName(result),
            Spi2Bus_ReadyLevel(), (unsigned long)Spi2Bus_IrqCount(), (unsigned long)Spi2Bus_IrqLastTick(),
            (unsigned)xPortGetFreeHeapSize(), (unsigned)xPortGetMinimumEverFreeHeapSize(),
            (unsigned)uxTaskGetStackHighWaterMark(NULL), (unsigned long)dropped,
            (unsigned long)trace_lost, (unsigned)transport.trace.overflow);
#endif
        HAL_GPIO_TogglePin(GPIOF, GPIO_PIN_12);
#if RW007_JOIN_DIAGNOSTIC
        if (wifi_state == RW_WIFI_STATE_CONNECTED) {
            if (transport.pending == 0U)
                (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000U));
            service_associated_link();
        } else {
            vTaskDelay(pdMS_TO_TICKS(1000U));
        }
#else
        vTaskDelay(pdMS_TO_TICKS(1000));
#endif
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
