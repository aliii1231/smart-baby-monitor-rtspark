#ifndef RW007_PROTOCOL_H
#define RW007_PROTOCOL_H
#include <stddef.h>
#include <stdint.h>

#define RW_HEADER_SIZE 16U
#define RW_PACKET_SIZE 1528U
/* Largest GET_SN value supported by this PoC, based on the confirmed 32-byte
 * response from the tested module. Larger firmware variants fail closed. */
#define RW_CMD_SN_MAX_VALUE_SIZE 32U
/* GET_VSR returned 24 bytes on the tested board. This is a PoC support
 * ceiling based on that observation, not a protocol-wide maximum. */
#define RW_CMD_VERSION_MAX_VALUE_SIZE 24U
typedef enum {
    RW_OK, RW_BUS_BUSY, RW_TIMEOUT, RW_IO_ERROR, RW_BAD_HEADER,
    RW_BAD_LENGTH, RW_BAD_SEQUENCE, RW_NOT_READY, RW_BAD_PACKET,
    RW_UNEXPECTED, RW_REMOTE_ERROR, RW_RX_TOO_SMALL
} RwStatus;
enum { RW_CMD_INIT = 0, RW_CMD_MAC = 2, RW_CMD_SN = 4, RW_CMD_VERSION = 5 };
typedef struct {
    uint16_t length;
    uint8_t ready, pending;
} RwSlaveHeader;

/* Diagnostic interpretation of one captured 16-byte slave header. The two
 * candidate statuses are independent; phase 4 validates its echoed sequence. */
typedef struct {
    uint8_t all_zero;
    uint8_t phase_type, flags, ready, rx_buffers, tx_buffers;
    uint16_t sequence, length;
    uint32_t magic1, magic2;
    RwStatus phase3_status, phase4_status;
} RwHeaderInspection;

/* Stable parser diagnostics. A field bit means that field was read from a
 * packet region whose actual bounds were checked; it does not mean the value
 * passed protocol validation. received_length and destination_capacity are
 * always recorded when a diagnostics object is supplied. */
typedef enum {
    RW_RESP_LEN_NONE = 0,
    RW_RESP_LEN_PACKET_TOO_SHORT = 1,
    RW_RESP_LEN_PACKET_TOO_LARGE = 2,
    RW_RESP_LEN_OUTER_TOO_LARGE = 3,
    RW_RESP_LEN_OUTER_MISMATCH = 4,
    RW_RESP_LEN_RESPONSE_TOO_SHORT = 5,
    RW_RESP_LEN_NESTED_MISMATCH = 6,
    RW_RESP_LEN_CALLER_CAPACITY = 7,
    RW_RESP_LEN_NULL_PACKET = 8,
    RW_RESP_LEN_NULL_LENGTH_OUTPUT = 9,
    RW_RESP_LEN_NULL_DESTINATION = 10,
    RW_RESP_LEN_COMMAND_MAXIMUM = 11
} RwResponseLengthReason;
enum {
    RW_RESP_FIELD_OUTER_LENGTH = 1U << 0,
    RW_RESP_FIELD_TYPE = 1U << 1,
    RW_RESP_FIELD_COMMAND = 1U << 2,
    RW_RESP_FIELD_VALUE_LENGTH = 1U << 3,
    RW_RESP_FIELD_REMOTE_RESULT = 1U << 4
};
typedef struct {
    size_t received_length;
    size_t destination_capacity;
    uint32_t declared_outer_length;
    uint32_t nested_value_length;
    uint32_t response_type;
    uint32_t command_id;
    uint32_t remote_result;
    uint8_t parsed_fields;
    RwResponseLengthReason length_reason;
} RwResponseDiagnostics;

void Rw_Header(uint8_t out[16], uint8_t phase, uint16_t seq, uint16_t length);
RwStatus Rw_ParseHeader(const uint8_t in[16], uint8_t phase, uint16_t seq,
                        RwSlaveHeader *out);
RwStatus Rw_InspectHeader(const uint8_t in[16], uint16_t expected_phase4_seq,
                          RwHeaderInspection *out);
RwStatus Rw_FormatHeaderBytes(char *out, size_t capacity,
                              const uint8_t header[16]);
uint16_t Rw_BoundedLogWaitMs(uint16_t requested_ms, uint16_t maximum_ms);
RwStatus Rw_Command(uint8_t out[RW_PACKET_SIZE], uint32_t command);
RwStatus Rw_Response(const uint8_t *packet, size_t length, uint32_t command,
                     uint8_t *value, size_t capacity, size_t *value_length);
RwStatus Rw_ResponseEx(const uint8_t *packet, size_t length, uint32_t command,
                       uint8_t *value, size_t capacity, size_t *value_length,
                       RwResponseDiagnostics *diagnostics);
/* Length-delimited ASCII version text: all bytes printable, with an optional
 * single trailing NUL. No terminator is required. */
uint8_t Rw_VersionTextValid(const uint8_t *value, size_t length);
uint16_t Rw_NextSequence(uint16_t seq);
const char *Rw_StatusName(RwStatus status);
uint16_t Rw_SpiDivisorFromBr(uint8_t br_bits);
#endif
