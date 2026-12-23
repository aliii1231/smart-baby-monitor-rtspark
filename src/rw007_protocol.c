/* Protocol adapted from Real-Thread RW007, copyright (C) 2018
 * Real-Thread Information Technology Ltd, SPDX-License-Identifier: Apache-2.0.
 * Reference 94df57f856bc2e8661022a379aa1c3d6a3bc5149; see docs/attribution.md.
 * Changes: explicit byte serialization, bounded parsing, no RT-Thread API/types. */
#include "rw007_protocol.h"
#include <stdio.h>
#include <string.h>

/* Compile-time ABI tripwire for the v4.0.3 RT-Thread declarations, using the
 * same ARM compiler/flags as the firmware. These mirror types are only used
 * to check sizes and offsets; all transmitted bytes below are serialized. */
#if defined(__ARM_ARCH) || defined(__thumb__)
typedef enum { RT_ABI_WLAN_NONE=0, RT_ABI_WLAN_STATION=1,
               RT_ABI_WLAN_AP=2, RT_ABI_WLAN_MODE_MAX=3 } RtWlanModeAbi;
typedef enum {
    RT_ABI_SECURITY_OPEN=0, RT_ABI_SECURITY_WEP_PSK=1,
    RT_ABI_SECURITY_WEP_SHARED=0x8001,
    RT_ABI_SECURITY_WPA_TKIP_PSK=0x00200002,
    RT_ABI_SECURITY_WPA_AES_PSK=0x00200004,
    RT_ABI_SECURITY_WPA2_AES_PSK=0x00400004,
    RT_ABI_SECURITY_WPA2_TKIP_PSK=0x00400002,
    RT_ABI_SECURITY_WPA2_MIXED_PSK=0x00400006,
    RT_ABI_SECURITY_WPS_OPEN=0x10000000,
    RT_ABI_SECURITY_WPS_SECURE=0x10000004,
    RT_ABI_SECURITY_UNKNOWN=-1
} RtWlanSecurityAbi;
typedef enum { RT_ABI_BAND_5GHZ=0, RT_ABI_BAND_2_4GHZ=1,
               RT_ABI_BAND_UNKNOWN=0x7fffffff } RtWlanBandAbi;
typedef struct { uint8_t len; uint8_t val[33]; } RtWlanSsidAbi;
typedef struct {
    RtWlanSecurityAbi security;
    RtWlanBandAbi band;
    uint32_t datarate;
    int16_t channel, rssi;
    RtWlanSsidAbi ssid;
    uint8_t bssid[6];
    uint8_t hidden;
} RtWlanInfoAbi;
typedef struct { RtWlanInfoAbi info; char passwd[32]; } Rw007ApInfoAbi;
_Static_assert(sizeof(RtWlanModeAbi) == 1U,
               "RT-Thread station enum ABI changed: review SET_MODE encoding");
_Static_assert(_Alignof(RtWlanModeAbi) == 1U,
               "RT-Thread station enum alignment changed");
_Static_assert(sizeof(RtWlanSecurityAbi) == 4U &&
               _Alignof(RtWlanSecurityAbi) == 4U &&
               sizeof(RtWlanBandAbi) == 4U &&
               _Alignof(RtWlanBandAbi) == 4U,
               "RT-Thread info enum ABI changed: review JOIN encoding");
_Static_assert(RT_ABI_BAND_5GHZ == RW_WIFI_BAND_5_GHZ &&
               RT_ABI_BAND_2_4GHZ == RW_WIFI_BAND_2_4_GHZ &&
               RT_ABI_BAND_UNKNOWN == RW_WIFI_BAND_UNKNOWN,
               "RT-Thread WLAN band values changed: review scan/JOIN handling");
_Static_assert(sizeof(RtWlanSsidAbi) == 34U &&
               _Alignof(RtWlanSsidAbi) == 1U &&
               offsetof(RtWlanSsidAbi, val) == 1U,
               "RT-Thread SSID layout changed: review JOIN encoding");
_Static_assert(sizeof(RtWlanInfoAbi) == RW_CMD_JOIN_INFO_SIZE &&
               _Alignof(RtWlanInfoAbi) == 4U &&
               offsetof(RtWlanInfoAbi, security) == 0U &&
               offsetof(RtWlanInfoAbi, band) == 4U &&
               offsetof(RtWlanInfoAbi, datarate) == 8U &&
               offsetof(RtWlanInfoAbi, channel) == 12U &&
               offsetof(RtWlanInfoAbi, rssi) == 14U &&
               offsetof(RtWlanInfoAbi, ssid) == 16U &&
               offsetof(RtWlanInfoAbi, bssid) == 50U &&
               offsetof(RtWlanInfoAbi, hidden) == 56U,
               "RT-Thread rt_wlan_info ABI changed: review JOIN encoding");
/* hidden ends at byte 57; the ABI's 4-byte alignment pads bytes 57..59. */
_Static_assert(sizeof(Rw007ApInfoAbi) == RW_CMD_JOIN_VALUE_SIZE &&
               _Alignof(Rw007ApInfoAbi) == 4U &&
               offsetof(Rw007ApInfoAbi, passwd) == RW_CMD_JOIN_INFO_SIZE,
               "RT-Thread rw007_ap_info_value ABI changed: review JOIN encoding");
#endif

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put32(uint8_t *p, uint32_t v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (i * 8));
}
static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}
static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
void Rw_Header(uint8_t out[16], uint8_t phase, uint16_t seq, uint16_t length)
{
    memset(out, 0, 16);
    out[1] = (uint8_t)((phase << 4) | 1U);
    out[4] = (uint8_t)seq; out[5] = (uint8_t)(seq >> 8);
    out[6] = (uint8_t)length; out[7] = (uint8_t)(length >> 8);
    put32(out + 8, 0x67452301U); put32(out + 12, 0xEFCDAB89U);
}
RwStatus Rw_ParseHeader(const uint8_t in[16], uint8_t phase, uint16_t seq,
                        RwSlaveHeader *out)
{
    if ((in[1] >> 4) != phase || get32(in + 8) != 0x98BADCFEU ||
        get32(in + 12) != 0x10325476U) return RW_BAD_HEADER;
    /* Phase 1 reports previous slave state; only phase 2 echoes this sequence. */
    if (phase == 4 && ((uint16_t)in[4] | ((uint16_t)in[5] << 8)) != seq)
        return RW_BAD_SEQUENCE;
    out->length = (uint16_t)in[6] | ((uint16_t)in[7] << 8);
    if (out->length > RW_PACKET_SIZE ||
        (out->length != 0 && out->length < 8)) return RW_BAD_LENGTH;
    out->ready = in[1] & 1U;
    out->pending = in[2] >> 4;
    return RW_OK;
}
RwStatus Rw_InspectHeader(const uint8_t in[16], uint16_t expected_phase4_seq,
                          RwHeaderInspection *out)
{
    if (in == NULL || out == NULL) return RW_BAD_LENGTH;
    memset(out, 0, sizeof(*out));
    uint8_t any = 0;
    for (size_t i = 0; i < RW_HEADER_SIZE; ++i) any |= in[i];
    out->all_zero = (uint8_t)(any == 0U);
    out->phase_type = in[1] >> 4;
    out->flags = in[1] & 0x0FU;
    out->ready = out->flags & 1U;
    out->rx_buffers = in[2] & 0x0FU;
    out->tx_buffers = in[2] >> 4;
    out->sequence = get16(in + 4);
    out->length = get16(in + 6);
    out->magic1 = get32(in + 8);
    out->magic2 = get32(in + 12);
    out->phase3_status = Rw_ParseHeader(in, 3U, 0U, &(RwSlaveHeader){0});
    out->phase4_status = Rw_ParseHeader(in, 4U, expected_phase4_seq,
                                        &(RwSlaveHeader){0});
    return RW_OK;
}
RwStatus Rw_FormatHeaderBytes(char *out, size_t capacity,
                              const uint8_t header[16])
{
    if (out == NULL || header == NULL || capacity < 48U) return RW_BAD_LENGTH;
    int written = snprintf(out, capacity,
        "%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
        header[0], header[1], header[2], header[3],
        header[4], header[5], header[6], header[7],
        header[8], header[9], header[10], header[11],
        header[12], header[13], header[14], header[15]);
    return written == 47 ? RW_OK : RW_BAD_LENGTH;
}
uint16_t Rw_BoundedLogWaitMs(uint16_t requested_ms, uint16_t maximum_ms)
{
    return requested_ms < maximum_ms ? requested_ms : maximum_ms;
}
RwStatus Rw_Command(uint8_t out[RW_PACKET_SIZE], uint32_t command)
{
    if (command != RW_CMD_INIT && command != RW_CMD_MAC &&
        command != RW_CMD_SN && command != RW_CMD_VERSION) return RW_UNEXPECTED;
    memset(out, 0, RW_PACKET_SIZE);
    put32(out, 8); put32(out + 4, 4); put32(out + 8, command);
    return RW_OK; /* packet payload: command u32 + zero argument length u32 */
}

static RwStatus encode_parameter_command(uint8_t *out, size_t capacity,
                                         uint32_t command,
                                         const uint8_t *argument,
                                         size_t argument_length,
                                         size_t *packet_length)
{
    size_t encoded_length;
    size_t padded_length;
    if (packet_length == NULL || out == NULL ||
        (argument_length != 0U && argument == NULL) ||
        argument_length > RW_PACKET_SIZE - 16U)
        return RW_BAD_LENGTH;
    encoded_length = 16U + argument_length;
    padded_length = (encoded_length + 3U) & ~(size_t)3U;
    if (padded_length > RW_PACKET_SIZE || capacity < padded_length)
        return RW_BAD_LENGTH;

    /* Transport clocks a four-byte padded transfer, so clear every byte that
     * can leave the MCU (including tail padding) to prevent stale TX data. */
    memset(out, 0, padded_length);
    put32(out, (uint32_t)(8U + argument_length));
    put32(out + 4U, 4U); /* DATA_TYPE_CMD */
    put32(out + 8U, command);
    put32(out + 12U, (uint32_t)argument_length);
    if (argument_length != 0U)
        memcpy(out + 16U, argument, argument_length);
    *packet_length = encoded_length;
    return RW_OK;
}

static uint8_t bssid_is_valid(const uint8_t bssid[6])
{
    uint8_t any = 0U;
    uint8_t all_ff = 1U;
    if (bssid == NULL) return 0U;
    for (size_t i = 0U; i < 6U; ++i) {
        any |= bssid[i];
        all_ff &= (uint8_t)(bssid[i] == 0xFFU);
    }
    return (uint8_t)(any != 0U && all_ff == 0U &&
                     (bssid[0] & 0x01U) == 0U);
}

RwStatus Rw_EncodeSetStationMode(uint8_t *out, size_t capacity,
                                 size_t *packet_length)
{
    /* v4.0.3 has NONE=0, STATION=1, AP=2, MODE_MAX=3. Under the active
     * ARM-GCC ABI the enum is one byte; the target static assert above pins it. */
    static const uint8_t station_mode = 1U;
    return encode_parameter_command(out, capacity, RW_CMD_SET_MODE,
                                    &station_mode, sizeof(station_mode),
                                    packet_length);
}

RwStatus Rw_EncodeScan(uint8_t *out, size_t capacity, size_t *packet_length)
{
    return encode_parameter_command(out, capacity, RW_CMD_SCAN, NULL, 0U,
                                    packet_length);
}

RwStatus Rw_EncodeJoin(uint8_t *out, size_t capacity,
                       const uint8_t *ssid, size_t ssid_length,
                       const uint8_t bssid[6],
                       uint32_t security, uint8_t channel,
                       const uint8_t *password, size_t password_length,
                       size_t *packet_length)
{
    uint8_t value[RW_CMD_JOIN_VALUE_SIZE] = {0};
    if (ssid == NULL || !bssid_is_valid(bssid) || ssid_length == 0U ||
        ssid_length > RW_CMD_JOIN_MAX_SSID_LENGTH ||
        channel < 1U || channel > 14U ||
        (security != RW_WIFI_SECURITY_OPEN &&
         security != RW_WIFI_SECURITY_WPA2_AES_PSK))
        return RW_BAD_PACKET;
    for (size_t i = 0U; i < ssid_length; ++i)
        if (ssid[i] == 0U) return RW_BAD_PACKET;

    if (security == RW_WIFI_SECURITY_OPEN) {
        if (password_length != 0U) return RW_BAD_PACKET;
    } else {
        if (password == NULL || password_length < 8U ||
            password_length > RW_CMD_JOIN_PASSWORD_MAX_LENGTH)
            return RW_BAD_PACKET;
        for (size_t i = 0U; i < password_length; ++i)
            if (password[i] < 0x20U || password[i] > 0x7EU)
                return RW_BAD_PACKET;
    }

    put32(value, security);                         /* info.security @ 0 */
    /* The pinned upstream wlan_join() sets the request band to 2.4 GHz,
     * independent of the scanned record's band member. */
    put32(value + 4U, RW_WIFI_BAND_2_4_GHZ);       /* info.band @ 4 */
    put32(value + 8U, 0U);                         /* info.datarate @ 8 */
    put16(value + 12U, channel);                   /* info.channel @ 12 */
    put16(value + 14U, 0U);                        /* info.rssi @ 14 */
    value[16] = (uint8_t)ssid_length;               /* info.ssid.len */
    memcpy(value + 17U, ssid, ssid_length);         /* val[33] @ 17 */
    /* Zero initialization supplies SSID terminator, hidden and padding. */
    memcpy(value + 50U, bssid, 6U);                 /* info.bssid @ 50 */
    if (password_length != 0U)
        memcpy(value + RW_CMD_JOIN_INFO_SIZE, password, password_length);
    /* passwd[32] is NUL-terminated by the pinned driver. The maximum supported
     * password is therefore 31 bytes; byte 31 remains an explicit terminator. */
    value[RW_CMD_JOIN_INFO_SIZE + password_length] = 0U;
    RwStatus result = encode_parameter_command(out, capacity, RW_CMD_JOIN,
                                                value, sizeof(value),
                                                packet_length);
    Rw_SecureClear(value, sizeof(value));
    return result;
}

RwStatus Rw_ParseCallbackEx(const uint8_t *p, size_t n, RwCallback *callback,
                            RwPacketDiagnostics *diag)
{
    if (diag != NULL) {
        memset(diag, 0, sizeof(*diag));
        diag->received_length = n;
    }
    if (callback == NULL) {
        return RW_BAD_LENGTH;
    }
    memset(callback, 0, sizeof(*callback));
    if (p == NULL || n < 8U || n > RW_PACKET_SIZE) {
        if (diag != NULL) diag->reason = RW_DIAG_PACKET_BOUNDS;
        return RW_BAD_LENGTH;
    }
    uint32_t payload = get32(p);
    uint32_t type = get32(p + 4U);
    if (diag != NULL) {
        diag->data_length = payload;
        diag->data_type = type;
        diag->parsed_fields = RW_PACKET_FIELD_DATA_LENGTH |
                              RW_PACKET_FIELD_DATA_TYPE;
    }
    if (payload > RW_PACKET_SIZE - 8U || (size_t)payload != n - 8U) {
        if (diag != NULL) diag->reason = RW_DIAG_OUTER_LENGTH;
        return RW_BAD_LENGTH;
    }
    if (type != RW_DATA_TYPE_CALLBACK) {
        if (diag != NULL) diag->reason = RW_DIAG_UNSUPPORTED_TYPE;
        return RW_UNEXPECTED;
    }
    if (payload < 12U) {
        if (diag != NULL) diag->reason = RW_DIAG_CALLBACK_ENVELOPE;
        return RW_BAD_PACKET;
    }

    uint32_t event = get32(p + 8U);
    uint32_t value_length = get32(p + 12U);
    uint32_t result = get32(p + 16U);
    if (diag != NULL) {
        diag->event_id = event;
        diag->value_length = value_length;
        diag->remote_result = result;
        diag->parsed_fields |= RW_PACKET_FIELD_EVENT_ID |
                               RW_PACKET_FIELD_VALUE_LENGTH |
                               RW_PACKET_FIELD_RESULT;
    }
    if (value_length != payload - 12U) {
        if (diag != NULL) diag->reason = RW_DIAG_NESTED_LENGTH;
        return RW_BAD_LENGTH;
    }

    callback->event_id = event;
    callback->value_length = value_length;
    callback->remote_result = result;
    switch (event) {
    case RW_WLAN_EVENT_CONNECT:
        if (value_length != 0U) {
            if (diag != NULL) diag->reason = RW_DIAG_CALLBACK_VALUE_LENGTH;
            return RW_BAD_LENGTH;
        }
        callback->kind = RW_CALLBACK_CONNECTED;
        break;
    case RW_WLAN_EVENT_CONNECT_FAIL:
        if (value_length != 0U) {
            if (diag != NULL) diag->reason = RW_DIAG_CALLBACK_VALUE_LENGTH;
            return RW_BAD_LENGTH;
        }
        callback->kind = RW_CALLBACK_CONNECT_FAILED;
        break;
    case RW_WLAN_EVENT_DISCONNECT:
        if (value_length != 0U) {
            if (diag != NULL) diag->reason = RW_DIAG_CALLBACK_VALUE_LENGTH;
            return RW_BAD_LENGTH;
        }
        callback->kind = RW_CALLBACK_DISCONNECTED;
        break;
    case RW_WLAN_EVENT_SCAN_REPORT: {
        /* The pinned driver exposes resp.value as one rt_wlan_info with
         * buff.len=sizeof(rt_wlan_info), irrespective of trailing bytes in
         * resp.len. Require the complete known 60-byte prefix and leave any
         * extension bytes opaque and unparsed. */
        if (value_length < RW_CMD_JOIN_INFO_SIZE) {
            if (diag != NULL) diag->reason = RW_DIAG_SCAN_RECORD_SHORT;
            return RW_BAD_LENGTH;
        }
        const uint8_t *info = p + 20U;
        callback->kind = RW_CALLBACK_SCAN_AP;
        callback->security = get32(info);
        callback->band = get32(info + 4U);
        callback->datarate = get32(info + 8U);
        callback->channel = (int16_t)get16(info + 12U);
        callback->rssi = (int16_t)get16(info + 14U);
        callback->ssid_length = info[16];
        if (callback->ssid_length > RW_CMD_JOIN_MAX_SSID_LENGTH) {
            if (diag != NULL) diag->reason = RW_DIAG_SCAN_SSID_LENGTH;
            memset(callback, 0, sizeof(*callback));
            return RW_BAD_PACKET;
        }
        if (callback->ssid_length != 0U)
            memcpy(callback->ssid, info + 17U, callback->ssid_length);
        memcpy(callback->bssid, info + 50U, sizeof(callback->bssid));
        if (diag != NULL) {
            diag->scan_extra_length = value_length - RW_CMD_JOIN_INFO_SIZE;
            diag->parsed_fields |= RW_PACKET_FIELD_SCAN_EXTRA;
        }
        break;
    }
    case RW_WLAN_EVENT_SCAN_DONE:
        callback->kind = RW_CALLBACK_SCAN_DONE;
        break;
    default:
        /* A valid envelope with an unknown ID is surfaced without interpreting
         * its value or mutating the connection state. */
        callback->kind = RW_CALLBACK_UNKNOWN;
        break;
    }
    return RW_OK;
}

RwStatus Rw_ParseCallback(const uint8_t *p, size_t n, RwCallback *callback)
{
    return Rw_ParseCallbackEx(p, n, callback, NULL);
}

RwStatus Rw_WifiApplyCallback(RwWifiState *state, const RwCallback *callback)
{
    if (state == NULL || callback == NULL) return RW_BAD_LENGTH;
    switch (callback->kind) {
    case RW_CALLBACK_CONNECTED:
        if (*state != RW_WIFI_STATE_ASSOCIATING ||
            callback->remote_result != 0U) return RW_UNEXPECTED;
        *state = RW_WIFI_STATE_CONNECTED;
        return RW_OK;
    case RW_CALLBACK_CONNECT_FAILED:
        if (*state != RW_WIFI_STATE_ASSOCIATING) return RW_UNEXPECTED;
        *state = RW_WIFI_STATE_FAULT;
        return RW_OK;
    case RW_CALLBACK_DISCONNECTED:
        if (*state == RW_WIFI_STATE_DISCONNECTED) return RW_OK;
        if (*state != RW_WIFI_STATE_CONNECTED &&
            *state != RW_WIFI_STATE_ASSOCIATING) return RW_UNEXPECTED;
        *state = RW_WIFI_STATE_DISCONNECTED;
        return RW_OK;
    case RW_CALLBACK_SCAN_AP:
    case RW_CALLBACK_SCAN_DONE: return RW_OK;
    case RW_CALLBACK_UNKNOWN: return RW_UNEXPECTED;
    default: return RW_BAD_PACKET;
    }
}

RwStatus Rw_WifiBeginAssociation(RwWifiState *state)
{
    if (state == NULL) return RW_BAD_LENGTH;
    if (*state != RW_WIFI_STATE_STATION &&
        *state != RW_WIFI_STATE_DISCONNECTED) return RW_UNEXPECTED;
    *state = RW_WIFI_STATE_ASSOCIATING;
    return RW_OK;
}

void Rw_WifiAssociationTimeout(RwWifiState *state)
{
    if (state != NULL && *state == RW_WIFI_STATE_ASSOCIATING)
        *state = RW_WIFI_STATE_FAULT;
}

const char *Rw_WifiStateName(RwWifiState state)
{
    static const char *const names[] = {
        "IDENTIFIED", "STATION", "ASSOCIATING", "ASSOCIATED",
        "DISCONNECTED", "FAULT"
    };
    return (unsigned)state < sizeof(names)/sizeof(names[0])
        ? names[state] : "UNKNOWN";
}

const char *Rw_CallbackName(RwCallbackKind kind)
{
    static const char *const names[] = {
        "unknown", "connected", "connect-failed", "disconnected",
        "scan-ap", "scan-done"
    };
    return (unsigned)kind < sizeof(names)/sizeof(names[0])
        ? names[kind] : "invalid";
}

static const char *callback_phase_name(RwCallbackPhase phase)
{
    static const char *const names[] = {
        "OTHER", "JOIN_SUBMIT", "JOIN_WAIT", "LINK_SERVICE",
        "POST_DISCONNECT"
    };
    return (unsigned)phase < sizeof(names)/sizeof(names[0])
        ? names[phase] : "UNKNOWN";
}

static const char *callback_decision_name(RwCallbackDecision decision)
{
    static const char *const names[] = {
        "ACCEPTED", "REJECTED", "IGNORED", "PROVISIONAL"
    };
    return (unsigned)decision < sizeof(names)/sizeof(names[0])
        ? names[decision] : "UNKNOWN";
}

RwStatus Rw_CallbackTraceAppendForAttempt(RwCallbackTrace *trace,
                                const RwCallback *callback,
                                RwCallbackPhase phase,
                                RwWifiState state_before,
                                RwWifiState state_after,
                                RwStatus apply_status,
                                RwCallbackDecision decision,
                                uint32_t attempt_id,
                                const RwCallbackTraceRecord **record)
{
    if (record != NULL) *record = NULL;
    if (trace == NULL || callback == NULL) return RW_BAD_LENGTH;
    ++trace->next_sequence;
    if (trace->count >= RW_CALLBACK_TRACE_CAPACITY) {
        ++trace->overflow;
        return RW_RX_TOO_SMALL;
    }

    RwCallbackTraceRecord *slot = &trace->records[trace->count++];
    slot->sequence = trace->next_sequence;
    slot->event_id = callback->event_id;
    slot->remote_result = callback->remote_result;
    slot->value_length = callback->value_length;
    slot->kind = callback->kind;
    slot->state_before = state_before;
    slot->state_after = state_after;
    slot->apply_status = apply_status;
    slot->phase = phase;
    slot->decision = decision;
    slot->attempt_id = attempt_id;
    if (record != NULL) *record = slot;
    return RW_OK;
}

RwStatus Rw_CallbackTraceAppend(RwCallbackTrace *trace,
                                const RwCallback *callback,
                                RwCallbackPhase phase,
                                RwWifiState state_before,
                                RwWifiState state_after,
                                RwStatus apply_status,
                                RwCallbackDecision decision,
                                const RwCallbackTraceRecord **record)
{
    return Rw_CallbackTraceAppendForAttempt(trace, callback, phase,
        state_before, state_after, apply_status, decision, 0U, record);
}

RwStatus Rw_FormatCallbackTrace(char *out, size_t capacity,
                                const RwCallbackTraceRecord *record)
{
    if (out == NULL || capacity == 0U || record == NULL) return RW_BAD_LENGTH;
    int written = snprintf(out, capacity,
        "RW007 cb seq=%lu attempt=%lu phase=%s event=%lu kind=%s rr=%lu vl=%lu decision=%s parse=OK status=%s state=%s>%s",
        (unsigned long)record->sequence,
        (unsigned long)record->attempt_id,
        callback_phase_name(record->phase),
        (unsigned long)record->event_id, Rw_CallbackName(record->kind),
        (unsigned long)record->remote_result,
        (unsigned long)record->value_length,
        callback_decision_name(record->decision),
        Rw_StatusName(record->apply_status),
        Rw_WifiStateName(record->state_before),
        Rw_WifiStateName(record->state_after));
    if (written < 0 || (size_t)written >= capacity) {
        out[0] = '\0';
        return RW_BAD_LENGTH;
    }
    return RW_OK;
}

RwStatus Rw_ClaimJoinAttempt(uint8_t *attempted, RwWifiState state)
{
    if (attempted == NULL) return RW_BAD_LENGTH;
    if (*attempted != 0U ||
        (state != RW_WIFI_STATE_STATION &&
         state != RW_WIFI_STATE_DISCONNECTED))
        return RW_UNEXPECTED;
    *attempted = 1U;
    return RW_OK;
}

void Rw_ReconnectPolicyReset(RwReconnectPolicy *policy)
{
    if (policy == NULL) return;
    memset(policy, 0, sizeof(*policy));
}

uint32_t Rw_ReconnectPolicySchedule(RwReconnectPolicy *policy,
                                    uint32_t now_ms)
{
    uint32_t delay_ms;
    if (policy == NULL) return 30000U;
    if (policy->armed != 0U)
    {
        const int32_t remaining = (int32_t)(policy->retry_at_ms - now_ms);
        return remaining > 0 ? (uint32_t)remaining : 0U;
    }

    if (policy->failures < 5U)
    {
        delay_ms = 1000U << policy->failures;
        ++policy->failures;
    }
    else
    {
        delay_ms = 30000U;
        policy->failures = 6U;
    }
    policy->retry_at_ms = now_ms + delay_ms;
    policy->armed = 1U;
    return delay_ms;
}

uint8_t Rw_ReconnectPolicyTakeDue(RwReconnectPolicy *policy,
                                  uint32_t now_ms)
{
    if (policy == NULL || policy->armed == 0U ||
        (int32_t)(now_ms - policy->retry_at_ms) < 0)
        return 0U;
    policy->armed = 0U;
    return 1U;
}

static void increment_join_counter(uint32_t *counter)
{
    if (counter != NULL && *counter != UINT32_MAX) ++*counter;
}

RwStatus Rw_JoinAttemptBegin(RwJoinAttempt *attempt, uint32_t attempt_id,
                             uint32_t timeout_ms)
{
    if (attempt == NULL || attempt_id == 0U) return RW_BAD_LENGTH;
    if (attempt->open != 0U) return RW_UNEXPECTED;
    uint32_t stale_events = attempt->stale_events;
    memset(attempt, 0, sizeof(*attempt));
    attempt->open = 1U;
    attempt->attempt_id = attempt_id;
    attempt->timeout_ms = timeout_ms;
    attempt->stale_events = stale_events;
    return RW_OK;
}

RwStatus Rw_JoinAttemptAck(RwJoinAttempt *attempt, RwWifiState *state,
                           RwStatus ack_status, uint32_t now_tick)
{
    if (attempt == NULL || state == NULL) return RW_BAD_LENGTH;
    if (attempt->open == 0U || attempt->acked != 0U) return RW_UNEXPECTED;
    if (ack_status != RW_OK) {
        *state = RW_WIFI_STATE_FAULT;
        Rw_JoinAttemptClose(attempt);
        return ack_status;
    }
    attempt->acked = 1U;
    attempt->start_tick = now_tick;
    return RW_OK;
}

uint8_t Rw_JoinAttemptExpired(const RwJoinAttempt *attempt,
                              uint32_t now_tick)
{
    if (attempt == NULL || attempt->open == 0U || attempt->acked == 0U ||
        attempt->connected != 0U)
        return 0U;
    return (uint32_t)(now_tick - attempt->start_tick) >= attempt->timeout_ms
        ? 1U : 0U;
}

RwStatus Rw_JoinAttemptApply(RwJoinAttempt *attempt, RwWifiState *state,
                             const RwCallback *callback, uint32_t now_tick,
                             RwCallbackDecision *decision)
{
    if (decision != NULL) *decision = RW_CALLBACK_DECISION_IGNORED;
    if (attempt == NULL || state == NULL || callback == NULL)
        return RW_BAD_LENGTH;
    if (attempt->open == 0U ||
        Rw_JoinAttemptExpired(attempt, now_tick) != 0U) {
        increment_join_counter(&attempt->stale_events);
        return RW_OK;
    }

    switch (callback->kind) {
    case RW_CALLBACK_CONNECTED:
        if (attempt->connected != 0U ||
            *state != RW_WIFI_STATE_ASSOCIATING) {
            increment_join_counter(&attempt->stale_events);
            return RW_OK;
        }
        if (callback->remote_result != 0U) {
            *state = RW_WIFI_STATE_FAULT;
            if (decision != NULL) *decision = RW_CALLBACK_DECISION_REJECTED;
            return RW_REMOTE_ERROR;
        }
        attempt->connected = 1U;
        *state = RW_WIFI_STATE_CONNECTED;
        if (decision != NULL) *decision = RW_CALLBACK_DECISION_ACCEPTED;
        return RW_OK;

    case RW_CALLBACK_CONNECT_FAILED:
        if (attempt->connected != 0U ||
            *state != RW_WIFI_STATE_ASSOCIATING) {
            increment_join_counter(&attempt->stale_events);
            return RW_OK;
        }
        *state = RW_WIFI_STATE_FAULT;
        if (decision != NULL) *decision = RW_CALLBACK_DECISION_ACCEPTED;
        return RW_REMOTE_ERROR;

    case RW_CALLBACK_DISCONNECTED:
        if (attempt->connected == 0U) {
            if (*state != RW_WIFI_STATE_ASSOCIATING) {
                increment_join_counter(&attempt->stale_events);
                return RW_OK;
            }
            increment_join_counter(&attempt->provisional_disconnects);
            if (attempt->acked != 0U &&
                attempt->has_disconnect_after_ack == 0U) {
                attempt->has_disconnect_after_ack = 1U;
                attempt->first_disconnect_after_ack_ms =
                    (uint32_t)(now_tick - attempt->start_tick);
            }
            if (decision != NULL)
                *decision = RW_CALLBACK_DECISION_PROVISIONAL;
            return RW_OK;
        }
        if (*state != RW_WIFI_STATE_CONNECTED) {
            increment_join_counter(&attempt->stale_events);
            return RW_OK;
        }
        *state = RW_WIFI_STATE_DISCONNECTED;
        if (decision != NULL) *decision = RW_CALLBACK_DECISION_ACCEPTED;
        return RW_OK;

    default:
        increment_join_counter(&attempt->stale_events);
        return RW_OK;
    }
}

void Rw_JoinAttemptClose(RwJoinAttempt *attempt)
{
    if (attempt != NULL) attempt->open = 0U;
}

void Rw_PostDisconnectObservationBegin(RwPostDisconnectObservation *observation,
                                      uint32_t start_tick)
{
    if (observation == NULL) return;
    memset(observation, 0, sizeof(*observation));
    observation->start_tick = start_tick;
}

uint8_t Rw_PostDisconnectObservationActive(
    const RwPostDisconnectObservation *observation, uint32_t now_tick)
{
    if (observation == NULL ||
        observation->exchanges >= RW007_POST_DISCONNECT_MAX_EXCHANGES)
        return 0U;
    return (uint32_t)(now_tick - observation->start_tick) <
           RW007_POST_DISCONNECT_WINDOW_MS ? 1U : 0U;
}

uint8_t Rw_PostDisconnectObservationRecordExchange(
    RwPostDisconnectObservation *observation)
{
    if (observation == NULL ||
        observation->exchanges >= RW007_POST_DISCONNECT_MAX_EXCHANGES)
        return 0U;
    ++observation->exchanges;
    return 1U;
}

static void post_disconnect_increment(uint8_t *value)
{
    if (value != NULL && *value != UINT8_MAX) ++*value;
}

void Rw_PostDisconnectObservationRecordCallback(
    RwPostDisconnectObservation *observation)
{
    if (observation != NULL)
        post_disconnect_increment(&observation->callbacks);
}

void Rw_PostDisconnectObservationRecordMalformed(
    RwPostDisconnectObservation *observation)
{
    if (observation != NULL)
        post_disconnect_increment(&observation->malformed_packets);
}

void Rw_PostDisconnectObservationRecordTransportError(
    RwPostDisconnectObservation *observation)
{
    if (observation != NULL)
        post_disconnect_increment(&observation->transport_errors);
}

const char *Rw_PostDisconnectObservationStatus(
    const RwPostDisconnectObservation *observation)
{
    return observation != NULL && observation->callbacks != 0U
        ? "CALLBACKS_OBSERVED" : "NO_ADDITIONAL_CALLBACKS";
}

void Rw_ScanSummaryReset(RwScanSummary *summary)
{
    if (summary != NULL) memset(summary, 0, sizeof(*summary));
}

RwStatus Rw_ScanSummaryRecord(RwScanSummary *summary,
                              const RwCallback *callback)
{
    if (summary == NULL || callback == NULL) return RW_BAD_LENGTH;
    if (callback->kind == RW_CALLBACK_SCAN_AP) {
        if (summary->ap_count < RW_WIFI_SCAN_MAX_APS) {
            RwAccessPoint *ap = &summary->aps[summary->ap_count++];
            memset(ap, 0, sizeof(*ap));
            ap->ssid_length = callback->ssid_length;
            if (ap->ssid_length != 0U)
                memcpy(ap->ssid, callback->ssid, ap->ssid_length);
            memcpy(ap->bssid, callback->bssid, sizeof(ap->bssid));
            ap->security = callback->security;
            ap->band = callback->band;
            ap->datarate = callback->datarate;
            ap->channel = callback->channel;
            ap->rssi = callback->rssi;
        } else {
            summary->overflow = 1U;
        }
        return RW_OK;
    }
    if (callback->kind == RW_CALLBACK_SCAN_DONE) {
        summary->complete = 1U;
        return RW_OK;
    }
    return RW_UNEXPECTED;
}

RwApSelectionStatus Rw_SelectAccessPoint(const RwScanSummary *summary,
                                         const uint8_t *ssid,
                                         size_t ssid_length,
                                         RwAccessPoint *selected)
{
    if (summary == NULL || ssid == NULL || selected == NULL ||
        ssid_length == 0U || ssid_length > RW_CMD_JOIN_MAX_SSID_LENGTH)
        return RW_AP_SELECT_INVALID_ARGUMENT;
    if (summary->complete == 0U || summary->overflow != 0U)
        return RW_AP_SELECT_SCAN_INCOMPLETE;

    const RwAccessPoint *match = NULL;
    size_t matches = 0U;
    size_t count = summary->ap_count;
    if (count > RW_WIFI_SCAN_MAX_APS) return RW_AP_SELECT_SCAN_INCOMPLETE;
    for (size_t i = 0U; i < count; ++i) {
        const RwAccessPoint *ap = &summary->aps[i];
        if (ap->ssid_length == ssid_length &&
            memcmp(ap->ssid, ssid, ssid_length) == 0) {
            match = ap;
            ++matches;
        }
    }
    if (matches == 0U) return RW_AP_SELECT_NOT_FOUND;
    if (matches != 1U) return RW_AP_SELECT_AMBIGUOUS;
    if (match->security != RW_WIFI_SECURITY_WPA2_AES_PSK)
        return RW_AP_SELECT_UNSUPPORTED_SECURITY;
    if (match->channel < 1 || match->channel > 14)
        return RW_AP_SELECT_INVALID_CHANNEL;

    if (!bssid_is_valid(match->bssid))
        return RW_AP_SELECT_INVALID_BSSID;
    *selected = *match;
    return RW_AP_SELECT_OK;
}

const char *Rw_ApSelectionStatusName(RwApSelectionStatus status)
{
    static const char *const names[] = {
        "OK", "INVALID_ARGUMENT", "SCAN_INCOMPLETE", "NOT_FOUND",
        "AMBIGUOUS", "UNSUPPORTED_SECURITY", "UNSUPPORTED_BAND",
        "INVALID_CHANNEL", "INVALID_BSSID"
    };
    return (unsigned)status < sizeof(names) / sizeof(names[0])
        ? names[status] : "UNKNOWN";
}

RwStatus Rw_FormatApSelectionDiagnostic(char *out, size_t capacity,
                                        RwApSelectionStatus reason,
                                        uint8_t match_count,
                                        const RwAccessPoint *candidate)
{
    if (out == NULL || capacity == 0U) return RW_BAD_LENGTH;
    int count;
    if (candidate == NULL) {
        count = snprintf(out, capacity,
                         "RW007 JOIN AP selection=%s matches=%u band=NA channel=NA security=NA",
                         Rw_ApSelectionStatusName(reason),
                         (unsigned)match_count);
    } else {
        count = snprintf(out, capacity,
                         "RW007 JOIN AP sel=%s n=%u sec=0x%08lX band=%lu/0x%08lX le=%02X:%02X:%02X:%02X rate=%lu ch=%d/0x%04X rssi=%d",
                         Rw_ApSelectionStatusName(reason),
                         (unsigned)match_count,
                         (unsigned long)candidate->security,
                         (unsigned long)candidate->band,
                         (unsigned long)candidate->band,
                         (unsigned)(candidate->band & 0xFFU),
                         (unsigned)((candidate->band >> 8) & 0xFFU),
                         (unsigned)((candidate->band >> 16) & 0xFFU),
                         (unsigned)((candidate->band >> 24) & 0xFFU),
                         (unsigned long)candidate->datarate,
                         (int)candidate->channel,
                         (unsigned)(uint16_t)candidate->channel,
                         (int)candidate->rssi);
    }
    return count >= 0 && (size_t)count < capacity ? RW_OK : RW_BAD_LENGTH;
}

static RwStatus station_ethernet_frame_length(const uint8_t *packet,
                                              size_t packet_length,
                                              size_t *frame_length)
{
    if (frame_length != NULL) *frame_length = 0U;
    if (packet == NULL || frame_length == NULL ||
        packet_length < RW_STA_ETH_ENVELOPE_SIZE ||
        packet_length > RW_PACKET_SIZE) return RW_BAD_LENGTH;
    uint32_t data_length = get32(packet);
    uint32_t data_type = get32(packet + 4U);
    if (data_length > RW_STA_ETH_MAX_FRAME_SIZE ||
        (size_t)data_length != packet_length - RW_STA_ETH_ENVELOPE_SIZE)
        return RW_BAD_LENGTH;
    if (data_type != RW_DATA_TYPE_STA_ETH) return RW_UNEXPECTED;
    if (data_length < RW_STA_ETH_MIN_FRAME_SIZE) return RW_BAD_PACKET;
    *frame_length = (size_t)data_length;
    return RW_OK;
}

RwStatus Rw_EncodeStationEthernet(uint8_t *packet, size_t packet_capacity,
                                  const uint8_t *frame, size_t frame_length,
                                  size_t *packet_length)
{
    if (packet_length == NULL) return RW_BAD_LENGTH;
    *packet_length = 0U;
    if (packet == NULL || frame == NULL ||
        frame_length < RW_STA_ETH_MIN_FRAME_SIZE ||
        frame_length > RW_STA_ETH_MAX_FRAME_SIZE)
        return RW_BAD_LENGTH;

    /* Rw_Exchange clocks a four-byte-rounded payload. Reserve and clear that
     * tail as well as the exact envelope+frame length so no stale bytes leave
     * the MCU. The envelope's data_len excludes its own eight bytes. */
    const size_t encoded_length = RW_STA_ETH_ENVELOPE_SIZE + frame_length;
    const size_t padded_length = (encoded_length + 3U) & ~(size_t)3U;
    if (padded_length > RW_PACKET_SIZE || packet_capacity < padded_length)
        return RW_BAD_LENGTH;

    /* memmove permits an in-place frame source such as packet+8. */
    memmove(packet + RW_STA_ETH_ENVELOPE_SIZE, frame, frame_length);
    put32(packet, (uint32_t)frame_length);
    put32(packet + 4U, RW_DATA_TYPE_STA_ETH);
    if (padded_length > encoded_length)
        memset(packet + encoded_length, 0, padded_length - encoded_length);
    *packet_length = encoded_length;
    return RW_OK;
}

RwStatus Rw_DecodeStationEthernet(const uint8_t *packet, size_t packet_length,
                                  uint8_t *frame, size_t frame_capacity,
                                  size_t *frame_length)
{
    size_t validated_length = 0U;
    if (frame_length != NULL) *frame_length = 0U;
    if (frame_length == NULL) return RW_BAD_LENGTH;

    RwStatus status = station_ethernet_frame_length(packet, packet_length,
                                                    &validated_length);
    if (status != RW_OK) return status;
    if (frame == NULL) return RW_BAD_LENGTH;
    if (frame_capacity < validated_length) return RW_RX_TOO_SMALL;

    /* All envelope, type, and destination checks precede the only copy. */
    memmove(frame, packet + RW_STA_ETH_ENVELOPE_SIZE, validated_length);
    *frame_length = validated_length;
    return RW_OK;
}

static RwStatus station_ethernet_rx_frame_info(const uint8_t *packet,
                                               size_t packet_length,
                                               size_t *frame_length,
                                               size_t *padding_length,
                                               uint8_t *padding_inconsistent)
{
    if (frame_length != NULL) *frame_length = 0U;
    if (padding_length != NULL) *padding_length = 0U;
    if (padding_inconsistent != NULL) *padding_inconsistent = 0U;
    if (packet == NULL || frame_length == NULL || packet_length <
        RW_STA_ETH_ENVELOPE_SIZE || packet_length > RW_PACKET_SIZE)
        return RW_BAD_LENGTH;

    const uint32_t data_length = get32(packet);
    const uint32_t data_type = get32(packet + 4U);
    if (data_length > RW_STA_ETH_MAX_FRAME_SIZE) return RW_BAD_LENGTH;
    if (data_type != RW_DATA_TYPE_STA_ETH) return RW_UNEXPECTED;

    const size_t exact_length = RW_STA_ETH_ENVELOPE_SIZE +
                                (size_t)data_length;
    const size_t rounded_length = (exact_length + 3U) & ~(size_t)3U;
    if (packet_length != exact_length && packet_length != rounded_length) {
        if (padding_inconsistent != NULL) *padding_inconsistent = 1U;
        return RW_BAD_LENGTH;
    }
    if (packet_length == rounded_length && rounded_length != exact_length) {
        for (size_t i = exact_length; i < rounded_length; ++i) {
            if (packet[i] != 0U) {
                if (padding_inconsistent != NULL)
                    *padding_inconsistent = 1U;
                return RW_BAD_LENGTH;
            }
        }
        if (padding_length != NULL)
            *padding_length = rounded_length - exact_length;
    }

    /* Parsing validates and classifies only. Callers discard short frames;
     * the copy decoder above retains its stricter 14-byte minimum. */
    *frame_length = (size_t)data_length;
    return RW_OK;
}

static uint8_t valid_unicast_ipv4(const uint8_t address[4])
{
    uint8_t any = 0U, all_ff = 1U;
    if (address == NULL) return 0U;
    for (size_t i = 0U; i < 4U; ++i) {
        any |= address[i];
        all_ff &= (uint8_t)(address[i] == 0xFFU);
    }
    return (uint8_t)(any != 0U && all_ff == 0U && address[0] != 0U &&
                     address[0] != 127U && address[0] < 224U);
}

uint8_t Rw_IsValidUnicastMac(const uint8_t mac[6])
{
    uint8_t any = 0U, all_ff = 1U;
    if (mac == NULL) return 0U;
    for (size_t i = 0U; i < 6U; ++i) {
        any |= mac[i];
        all_ff &= (uint8_t)(mac[i] == 0xFFU);
    }
    return (uint8_t)(any != 0U && all_ff == 0U && (mac[0] & 1U) == 0U);
}

RwStatus Rw_BuildArpRequest(uint8_t *frame, size_t frame_capacity,
                            const uint8_t station_mac[6],
                            const uint8_t station_ipv4[4],
                            const uint8_t gateway_ipv4[4],
                            size_t *frame_length)
{
    if (frame_length != NULL) *frame_length = 0U;
    if (frame == NULL || station_mac == NULL || station_ipv4 == NULL ||
        gateway_ipv4 == NULL || frame_length == NULL ||
        frame_capacity < RW_ARP_MIN_ETHERNET_FRAME_LENGTH)
        return RW_BAD_LENGTH;
    if (Rw_IsValidUnicastMac(station_mac) == 0U ||
        valid_unicast_ipv4(station_ipv4) == 0U ||
        valid_unicast_ipv4(gateway_ipv4) == 0U ||
        memcmp(station_ipv4, gateway_ipv4, 4U) == 0)
        return RW_BAD_PACKET;

    /* RFC 826 ARP request in a 60-byte Ethernet frame (no FCS). ARP itself
     * has no checksum; the zero tail is Ethernet minimum-frame padding. */
    memset(frame, 0, RW_ARP_MIN_ETHERNET_FRAME_LENGTH);
    memset(frame, 0xFF, 6U);
    memcpy(frame + 6U, station_mac, 6U);
    frame[12] = 0x08U; frame[13] = 0x06U;
    frame[14] = 0x00U; frame[15] = 0x01U; /* Ethernet hardware type. */
    frame[16] = 0x08U; frame[17] = 0x00U; /* IPv4 protocol type. */
    frame[18] = 6U; frame[19] = 4U;
    frame[20] = 0x00U; frame[21] = 0x01U; /* ARP request. */
    memcpy(frame + 22U, station_mac, 6U);  /* sender hardware address. */
    memcpy(frame + 28U, station_ipv4, 4U);
    /* Target hardware address remains zero for an ARP request. */
    memcpy(frame + 38U, gateway_ipv4, 4U);
    *frame_length = RW_ARP_MIN_ETHERNET_FRAME_LENGTH;
    return RW_OK;
}

RwStatus Rw_BuildArpProbe(uint8_t *frame, size_t frame_capacity,
                          const uint8_t station_mac[6],
                          const uint8_t target_ipv4[4],
                          size_t *frame_length)
{
    if (frame_length != NULL) *frame_length = 0U;
    if (frame == NULL || station_mac == NULL || target_ipv4 == NULL ||
        frame_length == NULL ||
        frame_capacity < RW_ARP_MIN_ETHERNET_FRAME_LENGTH)
        return RW_BAD_LENGTH;
    if (Rw_IsValidUnicastMac(station_mac) == 0U ||
        valid_unicast_ipv4(target_ipv4) == 0U)
        return RW_BAD_PACKET;

    /* RFC 5227 Probe: broadcast ARP Request, SPA=0, THA=0, TPA=target.
     * The Ethernet minimum frame is padded to 60 bytes (excluding FCS). */
    memset(frame, 0, RW_ARP_MIN_ETHERNET_FRAME_LENGTH);
    memset(frame, 0xFF, 6U);
    memcpy(frame + 6U, station_mac, 6U);
    frame[12] = 0x08U; frame[13] = 0x06U;
    frame[14] = 0x00U; frame[15] = 0x01U;
    frame[16] = 0x08U; frame[17] = 0x00U;
    frame[18] = 6U; frame[19] = 4U;
    frame[20] = 0x00U; frame[21] = 0x01U;
    memcpy(frame + 22U, station_mac, 6U);
    /* SPA and THA remain zero for an RFC 5227 address-conflict probe. */
    memcpy(frame + 38U, target_ipv4, 4U);
    *frame_length = RW_ARP_MIN_ETHERNET_FRAME_LENGTH;
    return RW_OK;
}

RwStatus Rw_MatchArpReplyPacket(const uint8_t *packet, size_t packet_length,
                               const uint8_t station_mac[6],
                               const uint8_t station_ipv4[4],
                               const uint8_t gateway_ipv4[4],
                               uint8_t *matched, uint16_t *frame_length_out,
                               uint16_t *ethertype_out)
{
    if (matched != NULL) *matched = 0U;
    if (frame_length_out != NULL) *frame_length_out = 0U;
    if (ethertype_out != NULL) *ethertype_out = 0U;
    if (matched == NULL || frame_length_out == NULL || ethertype_out == NULL ||
        station_mac == NULL || station_ipv4 == NULL || gateway_ipv4 == NULL)
        return RW_BAD_LENGTH;
    if (Rw_IsValidUnicastMac(station_mac) == 0U ||
        valid_unicast_ipv4(station_ipv4) == 0U ||
        valid_unicast_ipv4(gateway_ipv4) == 0U ||
        memcmp(station_ipv4, gateway_ipv4, 4U) == 0)
        return RW_BAD_PACKET;

    size_t frame_length = 0U;
    RwStatus status = station_ethernet_rx_frame_info(packet, packet_length,
                                                     &frame_length, NULL, NULL);
    if (status != RW_OK) return status;
    if (frame_length > UINT16_MAX) return RW_BAD_LENGTH;
    *frame_length_out = (uint16_t)frame_length;
    if (frame_length < RW_STA_ETH_MIN_FRAME_SIZE) return RW_BAD_PACKET;

    const uint8_t *frame = packet + RW_STA_ETH_ENVELOPE_SIZE;
    const uint16_t ethertype = (uint16_t)(((uint16_t)frame[12] << 8) |
                                          frame[13]);
    *ethertype_out = ethertype;
    if (ethertype != 0x0806U) return RW_UNEXPECTED;
    if (frame_length < RW_ARP_IPV4_FRAME_LENGTH) return RW_BAD_PACKET;

    /* ARP header: Ethernet/IPv4, hlen=6, plen=4. A valid but unrelated ARP
     * packet is not malformed; it simply does not satisfy this probe. */
    if (frame[14] != 0x00U || frame[15] != 0x01U ||
        frame[16] != 0x08U || frame[17] != 0x00U ||
        frame[18] != 6U || frame[19] != 4U)
        return RW_BAD_PACKET;
    if (frame[20] != 0x00U || frame[21] != 0x02U)
        return RW_OK; /* Not an ARP reply. */
    if (Rw_IsValidUnicastMac(frame + 22U) == 0U ||
        memcmp(frame + 6U, frame + 22U, 6U) != 0)
        return RW_BAD_PACKET;
    if (memcmp(frame, station_mac, 6U) == 0 &&
        memcmp(frame + 22U, frame + 6U, 6U) == 0 &&
        memcmp(frame + 28U, gateway_ipv4, 4U) == 0 &&
        memcmp(frame + 32U, station_mac, 6U) == 0 &&
        memcmp(frame + 38U, station_ipv4, 4U) == 0)
        *matched = 1U;
    return RW_OK;
}

RwStatus Rw_MatchArpProbeReplyPacket(const uint8_t *packet,
                                    size_t packet_length,
                                    const uint8_t station_mac[6],
                                    const uint8_t target_ipv4[4],
                                    uint8_t *matched,
                                    uint16_t *frame_length_out,
                                    uint16_t *ethertype_out)
{
    static const uint8_t zero_ipv4[4] = {0U, 0U, 0U, 0U};
    if (matched != NULL) *matched = 0U;
    if (frame_length_out != NULL) *frame_length_out = 0U;
    if (ethertype_out != NULL) *ethertype_out = 0U;
    if (matched == NULL || frame_length_out == NULL ||
        ethertype_out == NULL || station_mac == NULL || target_ipv4 == NULL)
        return RW_BAD_LENGTH;
    if (Rw_IsValidUnicastMac(station_mac) == 0U ||
        valid_unicast_ipv4(target_ipv4) == 0U)
        return RW_BAD_PACKET;

    size_t frame_length = 0U;
    RwStatus status = station_ethernet_rx_frame_info(packet, packet_length,
                                                     &frame_length, NULL, NULL);
    if (status != RW_OK) return status;
    if (frame_length > UINT16_MAX) return RW_BAD_LENGTH;
    *frame_length_out = (uint16_t)frame_length;
    if (frame_length < RW_ARP_IPV4_FRAME_LENGTH) return RW_BAD_PACKET;

    const uint8_t *frame = packet + RW_STA_ETH_ENVELOPE_SIZE;
    const uint16_t ethertype = (uint16_t)(((uint16_t)frame[12] << 8) |
                                          frame[13]);
    *ethertype_out = ethertype;
    if (ethertype != 0x0806U) return RW_UNEXPECTED;
    if (frame[14] != 0x00U || frame[15] != 0x01U ||
        frame[16] != 0x08U || frame[17] != 0x00U ||
        frame[18] != 6U || frame[19] != 4U)
        return RW_BAD_PACKET;
    if (frame[20] != 0x00U || frame[21] != 0x02U)
        return RW_OK;
    if (Rw_IsValidUnicastMac(frame + 22U) == 0U ||
        memcmp(frame + 6U, frame + 22U, 6U) != 0)
        return RW_BAD_PACKET;

    /* A probe reply is addressed to the station MAC but has TPA=0. The
     * expected gateway is matched by its ARP sender IP; its MAC is not logged
     * or treated as authenticated. */
    if (memcmp(frame, station_mac, 6U) == 0 &&
        memcmp(frame + 28U, target_ipv4, 4U) == 0 &&
        memcmp(frame + 32U, station_mac, 6U) == 0 &&
        memcmp(frame + 38U, zero_ipv4, sizeof(zero_ipv4)) == 0)
        *matched = 1U;
    return RW_OK;
}

RwStatus Rw_StationPreflightHeader(const uint8_t phase4_header[16],
                                  uint16_t expected_sequence,
                                  uint8_t *slave_rx_buffers)
{
    if (slave_rx_buffers != NULL) *slave_rx_buffers = 0U;
    if (phase4_header == NULL || slave_rx_buffers == NULL)
        return RW_BAD_LENGTH;
    RwHeaderInspection inspection;
    RwStatus status = Rw_InspectHeader(phase4_header, expected_sequence,
                                      &inspection);
    if (status != RW_OK) return status;
    if (inspection.phase4_status != RW_OK)
        return inspection.phase4_status;
    *slave_rx_buffers = inspection.rx_buffers;
    return RW_OK;
}

RwStatus Rw_ArpProbeClaim(RwArpProbe *probe)
{
    if (probe == NULL) return RW_BAD_LENGTH;
    if (probe->attempted != 0U) return RW_UNEXPECTED;
    probe->attempted = 1U;
    return RW_OK;
}

RwStatus Rw_ArpProbeStartWait(RwArpProbe *probe, uint32_t now_tick)
{
    if (probe == NULL) return RW_BAD_LENGTH;
    if (probe->attempted == 0U || probe->wait_active != 0U ||
        probe->reply_matched != 0U) return RW_UNEXPECTED;
    probe->start_tick = now_tick;
    probe->wait_active = 1U;
    return RW_OK;
}

void Rw_ArpProbeStopWait(RwArpProbe *probe)
{
    if (probe != NULL) probe->wait_active = 0U;
}

void Rw_ArpProbeRecordMatch(RwArpProbe *probe)
{
    if (probe == NULL || probe->attempted == 0U) return;
    probe->reply_matched = 1U;
    probe->wait_active = 0U;
}

uint8_t Rw_ArpProbeExpired(const RwArpProbe *probe, uint32_t now_tick,
                           uint32_t timeout_ms)
{
    if (probe == NULL || probe->wait_active == 0U ||
        probe->reply_matched != 0U) return 0U;
    return (uint32_t)(now_tick - probe->start_tick) >= timeout_ms
        ? 1U : 0U;
}

RwStatus Rw_ParseStationEthernet(const uint8_t *packet, size_t length,
                                 size_t *frame_length)
{
    if (frame_length != NULL) *frame_length = 0U;
    if (frame_length == NULL) return RW_BAD_LENGTH;
    return station_ethernet_rx_frame_info(packet, length, frame_length,
                                          NULL, NULL);
}

static void rx_census_increment(uint32_t *counter)
{
    if (*counter != UINT32_MAX) ++*counter;
}

static void rx_census_add(uint32_t *counter, uint32_t amount)
{
    if (UINT32_MAX - *counter < amount) *counter = UINT32_MAX;
    else *counter += amount;
}

static void rx_census_record_first_bad(RwRxCensus *census,
                                       size_t rx_length,
                                       uint32_t advertised_length,
                                       uint8_t reason)
{
    if (census->first_bad_reason != RW_RX_CENSUS_BAD_NONE) return;
    census->first_bad_rx_length = rx_length > UINT32_MAX
        ? UINT32_MAX : (uint32_t)rx_length;
    census->first_bad_advertised_length = advertised_length;
    census->first_bad_reason = reason;
}

static uint8_t rx_census_record_ethertype(RwRxCensus *census,
                                          uint16_t ethertype)
{
    for (uint8_t i = 0U; i < census->ethertype_count; ++i) {
        if (census->ethertypes[i].ethertype == ethertype) {
            rx_census_increment(&census->ethertypes[i].count);
            return 1U;
        }
    }
    if (census->ethertype_count >= RW_RX_CENSUS_ETHERTYPE_CAPACITY) {
        rx_census_increment(&census->untracked_ethertype_frames);
        return 0U;
    }
    uint8_t index = census->ethertype_count++;
    census->ethertypes[index].ethertype = ethertype;
    census->ethertypes[index].count = 1U;
    return 1U;
}

void Rw_RxCensusReset(RwRxCensus *census)
{
    if (census != NULL) memset(census, 0, sizeof(*census));
}

uint8_t Rw_RxCensusClaimEntryProbe(RwRxCensus *census)
{
    if (census == NULL || census->entry_probe_claimed != 0U) return 0U;
    census->entry_probe_claimed = 1U;
    return 1U;
}

void Rw_RxCensusRecordExchange(RwRxCensus *census, uint32_t irq_before,
                              uint32_t irq_after, uint16_t received_length)
{
    if (census != NULL && received_length != 0U && irq_before == irq_after)
        rx_census_increment(&census->rx_packets_without_irq);
}

RwStatus Rw_RxCensusObserve(RwRxCensus *census, const uint8_t *packet,
                            size_t packet_length, uint8_t *frame_usable)
{
    if (frame_usable != NULL) *frame_usable = 0U;
    if (census == NULL || packet == NULL || frame_usable == NULL)
        return RW_BAD_LENGTH;
    if (packet_length > RW_PACKET_SIZE) {
        rx_census_increment(&census->oversized_packets);
        rx_census_record_first_bad(census, packet_length, UINT32_MAX,
                                   RW_RX_CENSUS_BAD_PACKET_OVERSIZE);
        return RW_BAD_LENGTH;
    }
    if (packet_length < RW_STA_ETH_ENVELOPE_SIZE) return RW_BAD_LENGTH;

    const uint32_t data_length = get32(packet);
    const uint32_t data_type = get32(packet + 4U);
    if (data_type != RW_DATA_TYPE_STA_ETH) return RW_UNEXPECTED;
    if (data_length > RW_STA_ETH_MAX_FRAME_SIZE) {
        rx_census_increment(&census->oversized_frames);
        rx_census_record_first_bad(census, packet_length, data_length,
                                   RW_RX_CENSUS_BAD_FRAME_OVERSIZE);
        return RW_BAD_LENGTH;
    }
    size_t frame_length = 0U, padding_length = 0U;
    uint8_t padding_inconsistent = 0U;
    RwStatus status = station_ethernet_rx_frame_info(packet, packet_length,
        &frame_length, &padding_length, &padding_inconsistent);
    if (status != RW_OK) {
        if (padding_inconsistent != 0U) {
            rx_census_increment(&census->padding_inconsistencies);
            rx_census_record_first_bad(census, packet_length, data_length,
                                       RW_RX_CENSUS_BAD_PADDING);
        }
        return status;
    }
    if (padding_length != 0U) {
        rx_census_increment(&census->padded_frames);
        rx_census_add(&census->padding_bytes, (uint32_t)padding_length);
    }

    rx_census_increment(&census->ethernet_frames);
    rx_census_add(&census->total_frame_bytes, (uint32_t)frame_length);
    if (census->has_frame == 0U) {
        census->minimum_frame_length = (uint16_t)frame_length;
        census->maximum_frame_length = (uint16_t)frame_length;
        census->has_frame = 1U;
    } else {
        if (frame_length < census->minimum_frame_length)
            census->minimum_frame_length = (uint16_t)frame_length;
        if (frame_length > census->maximum_frame_length)
            census->maximum_frame_length = (uint16_t)frame_length;
    }
    if ((frame_length & 3U) != 0U)
        rx_census_increment(&census->non_multiple_of_four_frame_lengths);
    if (frame_length == 42U)
        rx_census_increment(&census->frames_exactly_42_bytes);
    if (frame_length == 60U)
        rx_census_increment(&census->frames_exactly_60_bytes);

    uint8_t bin;
    if (frame_length <= 63U) bin = 0U;
    else if (frame_length <= 127U) bin = 1U;
    else if (frame_length <= 255U) bin = 2U;
    else if (frame_length <= 511U) bin = 3U;
    else if (frame_length <= 1023U) bin = 4U;
    else bin = 5U;
    rx_census_increment(&census->frame_length_bins[bin]);

    uint16_t ethertype = 0U;
    if (frame_length >= RW_STA_ETH_MIN_FRAME_SIZE) {
        ethertype = (uint16_t)(((uint16_t)packet[20U] << 8) | packet[21U]);
        (void)rx_census_record_ethertype(census, ethertype);
        if (ethertype == 0x0806U) {
            rx_census_increment(&census->arp_frames);
            if (census->has_arp_frame == 0U) {
                census->minimum_arp_frame_length = (uint16_t)frame_length;
                census->maximum_arp_frame_length = (uint16_t)frame_length;
                census->has_arp_frame = 1U;
            } else {
                if (frame_length < census->minimum_arp_frame_length)
                    census->minimum_arp_frame_length = (uint16_t)frame_length;
                if (frame_length > census->maximum_arp_frame_length)
                    census->maximum_arp_frame_length = (uint16_t)frame_length;
            }
            if (frame_length < RW_STA_ETH_MIN_WIRE_FRAME_NO_FCS_SIZE)
                rx_census_increment(&census->arp_frames_under_60_bytes);
        }
    }

    /* The usual host-side Ethernet representation omits the 4-byte FCS, so
     * frames below 60 bytes are counted and dropped as runts. FCS handling
     * by this module still needs hardware confirmation. */
    if (frame_length < RW_STA_ETH_MIN_WIRE_FRAME_NO_FCS_SIZE) {
        rx_census_increment(&census->runt_frames);
        return RW_OK;
    }

    *frame_usable = 1U;
    return RW_OK;
}

void Rw_RxCensusRecordCallback(RwRxCensus *census, uint32_t event_id)
{
    if (census == NULL) return;
    rx_census_increment(&census->callback_events_total);
    if (event_id == RW_WLAN_EVENT_CONNECT)
        rx_census_increment(&census->callback_event_1);
    else if (event_id == RW_WLAN_EVENT_CONNECT_FAIL)
        rx_census_increment(&census->callback_event_2);
    else if (event_id == RW_WLAN_EVENT_DISCONNECT)
        rx_census_increment(&census->callback_event_3);
    else
        rx_census_increment(&census->callback_event_other);
}

void Rw_SecureClear(void *buffer, size_t length)
{
    volatile uint8_t *p = (volatile uint8_t *)buffer;
    if (p == NULL) return;
    while (length-- != 0U) *p++ = 0U;
}

RwStatus Rw_FormatJoinStatus(char *out, size_t capacity, RwWifiState state,
                             RwStatus status)
{
    if (out == NULL || capacity == 0U) return RW_BAD_LENGTH;
    int count = snprintf(out, capacity, "RW007 JOIN state=%s status=%s",
                         Rw_WifiStateName(state), Rw_StatusName(status));
    return count >= 0 && (size_t)count < capacity ? RW_OK : RW_BAD_LENGTH;
}

uint8_t Rw_ScanDrainBudget(uint8_t advertised_pending)
{
    /* Upstream treats slave_tx_buf only as a nonzero continue signal; it does
     * not promise that the numeric value equals queued packet count. Bound
     * each drain burst to a fixed 16 phase exchanges. */
    if (advertised_pending == 0U) return 0U;
    if (advertised_pending > 15U) return 0U;
    return RW007_SCAN_DRAIN_MAX_PER_BURST;
}
RwStatus Rw_ResponseEx(const uint8_t *p, size_t n, uint32_t command,
                       uint8_t *value, size_t cap, size_t *len,
                       RwResponseDiagnostics *diag)
{
    if (diag != NULL) {
        memset(diag, 0, sizeof(*diag));
        diag->received_length = n;
        diag->destination_capacity = cap;
    }
    if (len == NULL) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_NULL_LENGTH_OUTPUT;
        return RW_BAD_LENGTH;
    }
    *len = 0;
    if (p == NULL) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_NULL_PACKET;
        return RW_BAD_LENGTH;
    }
    if (n < 8U) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_PACKET_TOO_SHORT;
        return RW_BAD_LENGTH;
    }
    if (n > RW_PACKET_SIZE) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_PACKET_TOO_LARGE;
        return RW_BAD_LENGTH;
    }
    uint32_t payload = get32(p);
    uint32_t type = get32(p + 4);
    if (diag != NULL) {
        diag->declared_outer_length = payload;
        diag->response_type = type;
        diag->parsed_fields |= RW_RESP_FIELD_OUTER_LENGTH | RW_RESP_FIELD_TYPE;
    }
    if (payload > RW_PACKET_SIZE - 8U) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_OUTER_TOO_LARGE;
        return RW_BAD_LENGTH;
    }
    if ((size_t)payload != n - 8U) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_OUTER_MISMATCH;
        return RW_BAD_LENGTH;
    }
    /* Valid asynchronous callbacks are not identification responses. */
    if (type == 6) return RW_UNEXPECTED;
    if (type != 5) return RW_BAD_PACKET;
    if (payload < 12U) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_RESPONSE_TOO_SHORT;
        return RW_BAD_PACKET;
    }
    uint32_t count = get32(p + 12);
    uint32_t response_command = get32(p + 8);
    uint32_t remote_result = get32(p + 16);
    if (diag != NULL) {
        diag->nested_value_length = count;
        diag->command_id = response_command;
        diag->remote_result = remote_result;
        diag->parsed_fields |= RW_RESP_FIELD_COMMAND |
                               RW_RESP_FIELD_VALUE_LENGTH |
                               RW_RESP_FIELD_REMOTE_RESULT;
    }
    if (count != payload - 12U) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_NESTED_MISMATCH;
        return RW_BAD_LENGTH;
    }
    if (response_command != command) return RW_UNEXPECTED;
    if (remote_result != 0U) return RW_REMOTE_ERROR;
    if ((command == RW_CMD_SN && count > RW_CMD_SN_MAX_VALUE_SIZE) ||
        (command == RW_CMD_VERSION && count > RW_CMD_VERSION_MAX_VALUE_SIZE)) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_COMMAND_MAXIMUM;
        return RW_BAD_LENGTH;
    }
    if ((size_t)count > cap) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_CALLER_CAPACITY;
        return RW_BAD_LENGTH;
    }
    if (count != 0U && value == NULL) {
        if (diag != NULL) diag->length_reason = RW_RESP_LEN_NULL_DESTINATION;
        return RW_BAD_LENGTH;
    }
    if (count != 0) memcpy(value, p + 20, count);
    *len = count;
    return RW_OK;
}
uint8_t Rw_VersionTextValid(const uint8_t *value, size_t length)
{
    if (value == NULL || length == 0U) return 0U;
    size_t text_length = length;
    if (value[length - 1U] == 0U) --text_length;
    if (text_length == 0U) return 0U;
    for (size_t i = 0U; i < text_length; ++i) {
        if (value[i] < 0x20U || value[i] > 0x7EU) return 0U;
    }
    return 1U;
}
RwStatus Rw_Response(const uint8_t *p, size_t n, uint32_t command,
                     uint8_t *value, size_t cap, size_t *len)
{
    return Rw_ResponseEx(p, n, command, value, cap, len, NULL);
}
uint16_t Rw_NextSequence(uint16_t seq)
{
    return (seq >= 65533U) ? 1U : (uint16_t)(seq + 1U);
}
uint16_t Rw_SpiDivisorFromBr(uint8_t br_bits)
{
    /* STM32F4 CR1.BR encodings 000..111 select fPCLK/2 .. /256. */
    return (br_bits <= 7U) ? (uint16_t)(2U << br_bits) : 0U;
}
const char *Rw_StatusName(RwStatus s)
{
    static const char *const names[] = { "OK", "BUS_BUSY", "TIMEOUT", "IO_ERROR",
        "BAD_HEADER", "BAD_LENGTH", "BAD_SEQUENCE", "NOT_READY", "BAD_PACKET",
        "UNEXPECTED", "REMOTE_ERROR", "RX_TOO_SMALL" };
    return (unsigned)s < sizeof(names)/sizeof(names[0]) ? names[s] : "UNKNOWN";
}
