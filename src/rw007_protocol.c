/* Protocol adapted from Real-Thread RW007, copyright (C) 2018
 * Real-Thread Information Technology Ltd, SPDX-License-Identifier: Apache-2.0.
 * Reference 94df57f856bc2e8661022a379aa1c3d6a3bc5149; see docs/attribution.md.
 * Changes: explicit byte serialization, bounded parsing, no RT-Thread API/types. */
#include "rw007_protocol.h"
#include <stdio.h>
#include <string.h>

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put32(uint8_t *p, uint32_t v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (i * 8));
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
