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
_Static_assert(sizeof(RtWlanSecurityAbi) == 4U && sizeof(RtWlanBandAbi) == 4U,
               "RT-Thread info enum ABI changed: review JOIN encoding");
_Static_assert(sizeof(RtWlanSsidAbi) == 34U &&
               offsetof(RtWlanSsidAbi, val) == 1U,
               "RT-Thread SSID layout changed: review JOIN encoding");
_Static_assert(sizeof(RtWlanInfoAbi) == RW_CMD_JOIN_INFO_SIZE &&
               offsetof(RtWlanInfoAbi, security) == 0U &&
               offsetof(RtWlanInfoAbi, band) == 4U &&
               offsetof(RtWlanInfoAbi, datarate) == 8U &&
               offsetof(RtWlanInfoAbi, channel) == 12U &&
               offsetof(RtWlanInfoAbi, rssi) == 14U &&
               offsetof(RtWlanInfoAbi, ssid) == 16U &&
               offsetof(RtWlanInfoAbi, bssid) == 50U &&
               offsetof(RtWlanInfoAbi, hidden) == 56U,
               "RT-Thread rt_wlan_info ABI changed: review JOIN encoding");
_Static_assert(sizeof(Rw007ApInfoAbi) == RW_CMD_JOIN_VALUE_SIZE &&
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
                       uint32_t security, uint8_t channel,
                       const uint8_t *password, size_t password_length,
                       size_t *packet_length)
{
    uint8_t value[RW_CMD_JOIN_VALUE_SIZE] = {0};
    if (ssid == NULL || ssid_length == 0U ||
        ssid_length > RW_CMD_JOIN_MAX_SSID_LENGTH ||
        (channel != 0U && channel > 14U) ||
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
    put32(value + 4U, RW_WIFI_BAND_2_4_GHZ);       /* info.band @ 4 */
    put32(value + 8U, 0U);                         /* info.datarate @ 8 */
    put16(value + 12U, channel);                   /* info.channel @ 12 */
    put16(value + 14U, 0U);                        /* info.rssi @ 14 */
    value[16] = (uint8_t)ssid_length;               /* info.ssid.len */
    memcpy(value + 17U, ssid, ssid_length);         /* val[33] @ 17 */
    /* Zero initialization supplies SSID terminator, BSSID, hidden and padding. */
    if (password_length != 0U)
        memcpy(value + RW_CMD_JOIN_INFO_SIZE, password, password_length);
    /* passwd[32] is NUL-terminated by the pinned driver. The maximum supported
     * password is therefore 31 bytes; byte 31 remains an explicit terminator. */
    value[RW_CMD_JOIN_INFO_SIZE + password_length] = 0U;
    return encode_parameter_command(out, capacity, RW_CMD_JOIN, value,
                                    sizeof(value), packet_length);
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
    if (type != 6U) { /* DATA_TYPE_CB; caller may handle DATA_TYPE_RESP. */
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
        callback->kind = RW_CALLBACK_CONNECTED;
        break;
    case RW_WLAN_EVENT_CONNECT_FAIL:
        callback->kind = RW_CALLBACK_CONNECT_FAILED;
        break;
    case RW_WLAN_EVENT_DISCONNECT:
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
        callback->channel = (int16_t)get16(info + 12U);
        callback->rssi = (int16_t)get16(info + 14U);
        callback->ssid_length = info[16];
        if (callback->ssid_length > RW_CMD_JOIN_MAX_SSID_LENGTH) {
            if (diag != NULL) diag->reason = RW_DIAG_SCAN_SSID_LENGTH;
            memset(callback, 0, sizeof(*callback));
            return RW_BAD_PACKET;
        }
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
    case RW_CALLBACK_CONNECTED: *state = RW_WIFI_STATE_CONNECTED; return RW_OK;
    case RW_CALLBACK_CONNECT_FAILED: *state = RW_WIFI_STATE_FAULT; return RW_OK;
    case RW_CALLBACK_DISCONNECTED: *state = RW_WIFI_STATE_DISCONNECTED; return RW_OK;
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
        "IDENTIFIED", "STATION", "ASSOCIATING", "CONNECTED",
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

void Rw_ScanSummaryReset(RwScanSummary *summary)
{
    if (summary != NULL) memset(summary, 0, sizeof(*summary));
}

RwStatus Rw_ScanSummaryRecord(RwScanSummary *summary,
                              const RwCallback *callback)
{
    if (summary == NULL || callback == NULL) return RW_BAD_LENGTH;
    if (callback->kind == RW_CALLBACK_SCAN_AP) {
        if (summary->ap_count < RW_WIFI_SCAN_MAX_APS) ++summary->ap_count;
        else summary->overflow = 1U;
        return RW_OK;
    }
    if (callback->kind == RW_CALLBACK_SCAN_DONE) {
        summary->complete = 1U;
        return RW_OK;
    }
    return RW_UNEXPECTED;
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
