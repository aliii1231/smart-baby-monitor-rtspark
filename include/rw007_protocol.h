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
#define RW_CMD_JOIN_INFO_SIZE 60U
#define RW_CMD_JOIN_PASSWORD_CAPACITY 32U
#define RW_CMD_JOIN_PASSWORD_MAX_LENGTH 31U
#define RW_CMD_JOIN_MAX_SSID_LENGTH 32U
#define RW_CMD_JOIN_VALUE_SIZE (RW_CMD_JOIN_INFO_SIZE + RW_CMD_JOIN_PASSWORD_CAPACITY)
#define RW_WIFI_SCAN_MAX_APS 16U

/* Values and offsets from RT-Thread v4.0.3 wlan_dev.h and the pinned RW007
 * driver. Security uses RT-Thread's bitfield values, not the separate Rust
 * crate's simplified enum discriminants. */
#define RW_WIFI_SECURITY_OPEN 0x00000000UL
#define RW_WIFI_SECURITY_WPA2_AES_PSK 0x00400004UL
#define RW_WIFI_BAND_2_4_GHZ 1UL
#define RW007_SCAN_DRAIN_MAX_PER_BURST 16U

enum {
    RW_WLAN_EVENT_CONNECT = 1U,
    RW_WLAN_EVENT_CONNECT_FAIL = 2U,
    RW_WLAN_EVENT_DISCONNECT = 3U,
    RW_WLAN_EVENT_SCAN_REPORT = 9U,
    RW_WLAN_EVENT_SCAN_DONE = 10U
};
typedef enum {
    RW_OK, RW_BUS_BUSY, RW_TIMEOUT, RW_IO_ERROR, RW_BAD_HEADER,
    RW_BAD_LENGTH, RW_BAD_SEQUENCE, RW_NOT_READY, RW_BAD_PACKET,
    RW_UNEXPECTED, RW_REMOTE_ERROR, RW_RX_TOO_SMALL
} RwStatus;
enum {
    RW_CMD_INIT = 0, RW_CMD_SET_MODE = 1, RW_CMD_MAC = 2, RW_CMD_SN = 4,
    RW_CMD_VERSION = 5, RW_CMD_SCAN = 6, RW_CMD_JOIN = 7
};
typedef enum {
    RW_WIFI_STATE_IDENTIFIED,
    RW_WIFI_STATE_STATION,
    RW_WIFI_STATE_ASSOCIATING,
    RW_WIFI_STATE_CONNECTED,
    RW_WIFI_STATE_DISCONNECTED,
    RW_WIFI_STATE_FAULT
} RwWifiState;
typedef enum {
    RW_CALLBACK_UNKNOWN,
    RW_CALLBACK_CONNECTED,
    RW_CALLBACK_CONNECT_FAILED,
    RW_CALLBACK_DISCONNECTED,
    RW_CALLBACK_SCAN_AP,
    RW_CALLBACK_SCAN_DONE
} RwCallbackKind;
typedef struct {
    RwCallbackKind kind;
    uint32_t event_id;
    uint32_t remote_result;
    uint32_t value_length;
    uint32_t security;
    uint32_t band;
    int16_t channel;
    int16_t rssi;
    uint8_t ssid_length;
} RwCallback;
typedef enum {
    RW_DIAG_NONE = 0,
    RW_DIAG_PACKET_BOUNDS = 1,
    RW_DIAG_OUTER_LENGTH = 2,
    RW_DIAG_UNSUPPORTED_TYPE = 3,
    RW_DIAG_CALLBACK_ENVELOPE = 4,
    RW_DIAG_NESTED_LENGTH = 5,
    RW_DIAG_SCAN_RECORD_SHORT = 6,
    RW_DIAG_SCAN_SSID_LENGTH = 7,
    RW_DIAG_TRANSPORT_HEADER = 8,
    RW_DIAG_TRANSPORT_SEQUENCE = 9,
    RW_DIAG_TRANSPORT_LENGTH = 10,
    RW_DIAG_PENDING_DRAIN_LIMIT = 11,
    RW_DIAG_SCAN_TIMEOUT = 12
} RwDiagnosticReason;
enum {
    RW_PACKET_FIELD_DATA_LENGTH = 1U << 0,
    RW_PACKET_FIELD_DATA_TYPE = 1U << 1,
    RW_PACKET_FIELD_EVENT_ID = 1U << 2,
    RW_PACKET_FIELD_VALUE_LENGTH = 1U << 3,
    RW_PACKET_FIELD_RESULT = 1U << 4,
    RW_PACKET_FIELD_SCAN_EXTRA = 1U << 5
};
typedef struct {
    size_t received_length;
    uint32_t data_length;
    uint32_t data_type;
    uint32_t event_id;
    uint32_t value_length;
    uint32_t remote_result;
    uint32_t scan_extra_length;
    uint8_t parsed_fields;
    RwDiagnosticReason reason;
} RwPacketDiagnostics;
typedef struct {
    uint8_t ap_count;
    uint8_t overflow;
    uint8_t complete;
} RwScanSummary;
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
/* Command encoders return total SPI payload bytes to pass as Rw_Exchange's
 * tx_length. Encoded fields are written explicitly little-endian. */
RwStatus Rw_EncodeSetStationMode(uint8_t *out, size_t capacity,
                                 size_t *packet_length);
RwStatus Rw_EncodeScan(uint8_t *out, size_t capacity, size_t *packet_length);
RwStatus Rw_EncodeJoin(uint8_t *out, size_t capacity,
                       const uint8_t *ssid, size_t ssid_length,
                       uint32_t security, uint8_t channel,
                       const uint8_t *password, size_t password_length,
                       size_t *packet_length);
RwStatus Rw_ParseCallback(const uint8_t *packet, size_t length,
                          RwCallback *callback);
RwStatus Rw_ParseCallbackEx(const uint8_t *packet, size_t length,
                            RwCallback *callback,
                            RwPacketDiagnostics *diagnostics);
RwStatus Rw_WifiApplyCallback(RwWifiState *state, const RwCallback *callback);
RwStatus Rw_WifiBeginAssociation(RwWifiState *state);
void Rw_WifiAssociationTimeout(RwWifiState *state);
const char *Rw_WifiStateName(RwWifiState state);
const char *Rw_CallbackName(RwCallbackKind kind);
void Rw_ScanSummaryReset(RwScanSummary *summary);
RwStatus Rw_ScanSummaryRecord(RwScanSummary *summary,
                              const RwCallback *callback);
uint8_t Rw_ScanDrainBudget(uint8_t advertised_pending);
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
