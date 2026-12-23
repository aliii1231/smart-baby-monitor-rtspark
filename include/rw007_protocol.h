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
#define RW_STA_ETH_ENVELOPE_SIZE 8U
#define RW_STA_ETH_MIN_FRAME_SIZE 14U
#define RW_STA_ETH_MIN_WIRE_FRAME_NO_FCS_SIZE 60U
#define RW_STA_ETH_MAX_FRAME_SIZE (RW_PACKET_SIZE - RW_STA_ETH_ENVELOPE_SIZE)
#define RW_ARP_IPV4_FRAME_LENGTH 42U
#define RW_ARP_MIN_ETHERNET_FRAME_LENGTH 60U
#define RW_ARP_REPLY_TIMEOUT_MS 2000U
#define RW_RX_CENSUS_ETHERTYPE_CAPACITY 8U
#define RW_RX_CENSUS_LENGTH_BIN_COUNT 6U
#define RW_CALLBACK_TRACE_CAPACITY 8U
#define RW007_POST_DISCONNECT_WINDOW_MS 5000U
#define RW007_POST_DISCONNECT_MAX_EXCHANGES 32U

/* Values and offsets from RT-Thread v4.0.3 wlan_dev.h and the pinned RW007
 * driver. Security uses RT-Thread's bitfield values, not the separate Rust
 * crate's simplified enum discriminants. */
#define RW_WIFI_SECURITY_OPEN 0x00000000UL
#define RW_WIFI_SECURITY_WPA2_AES_PSK 0x00400004UL
#define RW_WIFI_BAND_5_GHZ 0UL
#define RW_WIFI_BAND_2_4_GHZ 1UL
#define RW_WIFI_BAND_UNKNOWN 0x7FFFFFFFUL
#define RW007_SCAN_DRAIN_MAX_PER_BURST 16U

enum {
    RW_DATA_TYPE_STA_ETH = 1U,
    RW_DATA_TYPE_AP_ETH = 2U,
    RW_DATA_TYPE_PROMISC_ETH = 3U,
    RW_DATA_TYPE_COMMAND = 4U,
    RW_DATA_TYPE_RESPONSE = 5U,
    RW_DATA_TYPE_CALLBACK = 6U,
    RW_WLAN_EVENT_CONNECT = 1U,
    RW_WLAN_EVENT_CONNECT_FAIL = 2U,
    RW_WLAN_EVENT_DISCONNECT = 3U,
    RW_WLAN_EVENT_SCAN_REPORT = 9U,
    RW_WLAN_EVENT_SCAN_DONE = 10U
};
enum {
    RW_RX_CENSUS_BAD_NONE = 0U,
    RW_RX_CENSUS_BAD_PADDING = 1U,
    RW_RX_CENSUS_BAD_FRAME_OVERSIZE = 2U,
    RW_RX_CENSUS_BAD_PACKET_OVERSIZE = 3U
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
    uint8_t ssid[RW_CMD_JOIN_MAX_SSID_LENGTH];
    uint8_t bssid[6];
    RwCallbackKind kind;
    uint32_t event_id;
    uint32_t remote_result;
    uint32_t value_length;
    uint32_t security;
    uint32_t band;
    uint32_t datarate;
    int16_t channel;
    int16_t rssi;
    uint8_t ssid_length;
} RwCallback;
typedef enum {
    RW_CALLBACK_PHASE_OTHER,
    RW_CALLBACK_PHASE_JOIN_SUBMISSION,
    RW_CALLBACK_PHASE_ASSOCIATION_WAIT,
    RW_CALLBACK_PHASE_ASSOCIATED_SERVICE,
    RW_CALLBACK_PHASE_POST_DISCONNECT
} RwCallbackPhase;
typedef enum {
    RW_CALLBACK_DECISION_ACCEPTED,
    RW_CALLBACK_DECISION_REJECTED,
    RW_CALLBACK_DECISION_IGNORED,
    RW_CALLBACK_DECISION_PROVISIONAL
} RwCallbackDecision;
typedef struct {
    uint32_t sequence;
    uint32_t event_id;
    uint32_t remote_result;
    uint32_t value_length;
    RwCallbackKind kind;
    RwWifiState state_before;
    RwWifiState state_after;
    RwStatus apply_status;
    RwCallbackPhase phase;
    RwCallbackDecision decision;
    uint32_t attempt_id;
} RwCallbackTraceRecord;
typedef struct {
    RwCallbackTraceRecord records[RW_CALLBACK_TRACE_CAPACITY];
    uint8_t count;
    uint32_t next_sequence;
    uint32_t overflow;
} RwCallbackTrace;
typedef struct {
    uint32_t start_tick;
    uint8_t exchanges;
    uint8_t callbacks;
    uint8_t malformed_packets;
    uint8_t transport_errors;
} RwPostDisconnectObservation;
/* Zero-initialize before Begin. The first-post-ACK age is kept separately so
 * pre-ACK provisional events do not produce a misleading elapsed duration. */
typedef struct {
    uint8_t open;
    uint8_t acked;
    uint8_t connected;
    uint32_t provisional_disconnects;
    uint32_t stale_events;
    uint32_t attempt_id;
    uint32_t start_tick;
    uint32_t timeout_ms;
    uint8_t has_disconnect_after_ack;
    uint32_t first_disconnect_after_ack_ms;
} RwJoinAttempt;
typedef struct {
    uint32_t retry_at_ms;
    uint8_t failures;
    uint8_t armed;
} RwReconnectPolicy;
typedef struct {
    uint8_t ssid[RW_CMD_JOIN_MAX_SSID_LENGTH];
    uint8_t ssid_length;
    uint8_t bssid[6];
    uint32_t security;
    uint32_t band;
    uint32_t datarate;
    int16_t channel;
    int16_t rssi;
} RwAccessPoint;
typedef enum {
    RW_AP_SELECT_OK = 0,
    RW_AP_SELECT_INVALID_ARGUMENT,
    RW_AP_SELECT_SCAN_INCOMPLETE,
    RW_AP_SELECT_NOT_FOUND,
    RW_AP_SELECT_AMBIGUOUS,
    RW_AP_SELECT_UNSUPPORTED_SECURITY,
    RW_AP_SELECT_UNSUPPORTED_BAND,
    RW_AP_SELECT_INVALID_CHANNEL,
    RW_AP_SELECT_INVALID_BSSID
} RwApSelectionStatus;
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
    RW_DIAG_SCAN_TIMEOUT = 12,
    RW_DIAG_CALLBACK_VALUE_LENGTH = 13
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
    RwAccessPoint aps[RW_WIFI_SCAN_MAX_APS];
} RwScanSummary;
/* Passive, HAL-free counters. Ethernet frame count includes well-formed
 * runt envelopes; runt_frames are counted and dropped by the caller. */
typedef struct {
    uint16_t ethertype;
    uint32_t count;
} RwRxCensusEthertype;
typedef struct {
    uint32_t ethernet_frames;
    uint32_t runt_frames;
    uint32_t non_multiple_of_four_frame_lengths;
    uint32_t arp_frames;
    uint32_t arp_frames_under_60_bytes;
    uint16_t minimum_arp_frame_length;
    uint16_t maximum_arp_frame_length;
    uint32_t frames_exactly_42_bytes;
    uint32_t frames_exactly_60_bytes;
    uint32_t padding_inconsistencies;
    uint32_t padded_frames;
    uint32_t padding_bytes;
    uint32_t total_frame_bytes;
    uint16_t minimum_frame_length;
    uint16_t maximum_frame_length;
    uint32_t frame_length_bins[RW_RX_CENSUS_LENGTH_BIN_COUNT];
    RwRxCensusEthertype ethertypes[RW_RX_CENSUS_ETHERTYPE_CAPACITY];
    uint32_t untracked_ethertype_frames;
    uint32_t callback_events_total;
    uint32_t callback_event_1;
    uint32_t callback_event_2;
    uint32_t callback_event_3;
    uint32_t callback_event_other;
    uint32_t rx_packets_without_irq;
    uint32_t oversized_frames;
    uint32_t oversized_packets;
    uint32_t first_bad_rx_length;
    uint32_t first_bad_advertised_length;
    uint8_t first_bad_reason;
    uint8_t ethertype_count;
    uint8_t has_frame;
    uint8_t has_arp_frame;
    uint8_t entry_probe_claimed;
} RwRxCensus;
/* HAL-free one-shot state for the opt-in ARP diagnostic. */
typedef struct {
    uint8_t attempted;
    uint8_t wait_active;
    uint8_t reply_matched;
    uint32_t start_tick;
} RwArpProbe;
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
                       const uint8_t bssid[6],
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
RwStatus Rw_CallbackTraceAppend(RwCallbackTrace *trace,
                                const RwCallback *callback,
                                RwCallbackPhase phase,
                                RwWifiState state_before,
                                RwWifiState state_after,
                                RwStatus apply_status,
                                RwCallbackDecision decision,
                                const RwCallbackTraceRecord **record);
RwStatus Rw_CallbackTraceAppendForAttempt(
                                RwCallbackTrace *trace,
                                const RwCallback *callback,
                                RwCallbackPhase phase,
                                RwWifiState state_before,
                                RwWifiState state_after,
                                RwStatus apply_status,
                                RwCallbackDecision decision,
                                uint32_t attempt_id,
                                const RwCallbackTraceRecord **record);
RwStatus Rw_FormatCallbackTrace(char *out, size_t capacity,
                                const RwCallbackTraceRecord *record);
RwStatus Rw_ClaimJoinAttempt(uint8_t *attempted, RwWifiState state);
void Rw_ReconnectPolicyReset(RwReconnectPolicy *policy);
uint32_t Rw_ReconnectPolicySchedule(RwReconnectPolicy *policy,
                                    uint32_t now_ms);
uint8_t Rw_ReconnectPolicyTakeDue(RwReconnectPolicy *policy,
                                  uint32_t now_ms);
RwStatus Rw_JoinAttemptBegin(RwJoinAttempt *attempt, uint32_t attempt_id,
                             uint32_t timeout_ms);
RwStatus Rw_JoinAttemptAck(RwJoinAttempt *attempt, RwWifiState *state,
                           RwStatus ack_status, uint32_t now_tick);
uint8_t Rw_JoinAttemptExpired(const RwJoinAttempt *attempt,
                              uint32_t now_tick);
RwStatus Rw_JoinAttemptApply(RwJoinAttempt *attempt, RwWifiState *state,
                             const RwCallback *callback, uint32_t now_tick,
                             RwCallbackDecision *decision);
void Rw_JoinAttemptClose(RwJoinAttempt *attempt);
void Rw_PostDisconnectObservationBegin(RwPostDisconnectObservation *observation,
                                      uint32_t start_tick);
uint8_t Rw_PostDisconnectObservationActive(
    const RwPostDisconnectObservation *observation, uint32_t now_tick);
uint8_t Rw_PostDisconnectObservationRecordExchange(
    RwPostDisconnectObservation *observation);
void Rw_PostDisconnectObservationRecordCallback(
    RwPostDisconnectObservation *observation);
void Rw_PostDisconnectObservationRecordMalformed(
    RwPostDisconnectObservation *observation);
void Rw_PostDisconnectObservationRecordTransportError(
    RwPostDisconnectObservation *observation);
const char *Rw_PostDisconnectObservationStatus(
    const RwPostDisconnectObservation *observation);
void Rw_ScanSummaryReset(RwScanSummary *summary);
RwStatus Rw_ScanSummaryRecord(RwScanSummary *summary,
                              const RwCallback *callback);
RwApSelectionStatus Rw_SelectAccessPoint(const RwScanSummary *summary,
                                        const uint8_t *ssid,
                                        size_t ssid_length,
                                        RwAccessPoint *selected);
const char *Rw_ApSelectionStatusName(RwApSelectionStatus status);
RwStatus Rw_FormatApSelectionDiagnostic(char *out, size_t capacity,
                                        RwApSelectionStatus reason,
                                        uint8_t match_count,
                                        const RwAccessPoint *candidate);
uint8_t Rw_ScanDrainBudget(uint8_t advertised_pending);
RwStatus Rw_EncodeStationEthernet(uint8_t *packet, size_t packet_capacity,
                                 const uint8_t *frame, size_t frame_length,
                                 size_t *packet_length);
RwStatus Rw_DecodeStationEthernet(const uint8_t *packet, size_t packet_length,
                                 uint8_t *frame, size_t frame_capacity,
                                 size_t *frame_length);
uint8_t Rw_IsValidUnicastMac(const uint8_t mac[6]);
RwStatus Rw_BuildArpRequest(uint8_t *frame, size_t frame_capacity,
                            const uint8_t station_mac[6],
                            const uint8_t station_ipv4[4],
                            const uint8_t gateway_ipv4[4],
                            size_t *frame_length);
/* Builds a single RFC 5227-form ARP Probe: SPA=0, THA=0, TPA=target. */
RwStatus Rw_BuildArpProbe(uint8_t *frame, size_t frame_capacity,
                          const uint8_t station_mac[6],
                          const uint8_t target_ipv4[4],
                          size_t *frame_length);
/* Validates a complete station Ethernet envelope and its possible zero
 * four-byte tail. A valid 42-byte ARP frame is accepted without padding. */
RwStatus Rw_MatchArpReplyPacket(const uint8_t *packet, size_t packet_length,
                               const uint8_t station_mac[6],
                               const uint8_t station_ipv4[4],
                               const uint8_t gateway_ipv4[4],
                               uint8_t *matched, uint16_t *frame_length,
                               uint16_t *ethertype);
/* Matches an ARP reply from target_ipv4 to an RFC 5227 probe (TPA=0.0.0.0).
 * Does not authenticate the sender beyond checking IP and ARP/Ethernet fields. */
RwStatus Rw_MatchArpProbeReplyPacket(const uint8_t *packet,
                                    size_t packet_length,
                                    const uint8_t station_mac[6],
                                    const uint8_t target_ipv4[4],
                                    uint8_t *matched,
                                    uint16_t *frame_length,
                                    uint16_t *ethertype);
/* Validates a receive-only preflight header. SRDY is checked separately by
 * Rw_Exchange when a nonempty host payload is actually transferred. */
RwStatus Rw_StationPreflightHeader(const uint8_t phase4_header[16],
                                  uint16_t expected_sequence,
                                  uint8_t *slave_rx_buffers);
RwStatus Rw_ArpProbeClaim(RwArpProbe *probe);
RwStatus Rw_ArpProbeStartWait(RwArpProbe *probe, uint32_t now_tick);
void Rw_ArpProbeStopWait(RwArpProbe *probe);
void Rw_ArpProbeRecordMatch(RwArpProbe *probe);
uint8_t Rw_ArpProbeExpired(const RwArpProbe *probe, uint32_t now_tick,
                           uint32_t timeout_ms);
RwStatus Rw_ParseStationEthernet(const uint8_t *packet, size_t length,
                                size_t *frame_length);
void Rw_RxCensusReset(RwRxCensus *census);
/* Claims the single census-entry empty read. Returns 1 once after reset. */
uint8_t Rw_RxCensusClaimEntryProbe(RwRxCensus *census);
/* Counts a non-empty receive packet only when no PG11 IRQ edge was observed
 * during that exchange. */
void Rw_RxCensusRecordExchange(RwRxCensus *census, uint32_t irq_before,
                              uint32_t irq_after, uint16_t received_length);
/* Accepts exact envelope+frame length or four-byte-rounded length with zero
 * padding. A valid envelope carrying fewer than 60 bytes (assuming RX strips
 * Ethernet FCS) is counted as a runt and returns RW_OK with frame_usable=0;
 * malformed framing fails. */
RwStatus Rw_RxCensusObserve(RwRxCensus *census, const uint8_t *packet,
                            size_t packet_length, uint8_t *frame_usable);
void Rw_RxCensusRecordCallback(RwRxCensus *census, uint32_t event_id);
void Rw_SecureClear(void *buffer, size_t length);
RwStatus Rw_FormatJoinStatus(char *out, size_t capacity, RwWifiState state,
                            RwStatus status);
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
