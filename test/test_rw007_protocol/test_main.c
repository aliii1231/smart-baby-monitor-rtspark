#include <unity.h>
#include <string.h>
#include "rw007_transport.h"
void setUp(void) {}
void tearDown(void) {}
/* Independent fixtures transcribed from pinned header field offsets.
 * Python reference: struct.pack('<BBHHHII',0,0x11,0,0x1234,16,
 * 0x67452301,0xefcdab89). SN response = pack('<IIIII',15,5,4,3,0)+b'ABC'.
 * Tests never generate their expected bytes with the implementation. */
static const uint8_t header[] = {
    0,0x11,0,0,0x34,0x12,0x10,0,1,0x23,0x45,0x67,0x89,0xab,0xcd,0xef
};
static const uint8_t response[] = {
    15,0,0,0, 5,0,0,0, 4,0,0,0, 3,0,0,0, 0,0,0,0, 'A','B','C'
};
/* Independent Python fixture:
 * struct.pack('<IIIII',44,5,4,32,0) + bytes(range(0xA0,0xC0)).
 * This is the user-observed 52-byte shape with 32 opaque value bytes. */
static const uint8_t response_52_value_32[] = {
    44,0,0,0, 5,0,0,0, 4,0,0,0, 32,0,0,0, 0,0,0,0,
    0xA0,0xA1,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,
    0xA8,0xA9,0xAA,0xAB,0xAC,0xAD,0xAE,0xAF,
    0xB0,0xB1,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,
    0xB8,0xB9,0xBA,0xBB,0xBC,0xBD,0xBE,0xBF
};
/* Independent Python fixture:
 * struct.pack('<IIIII',45,5,4,33,0) + bytes(range(1,34)).
 * Its 33-byte value is one byte above the PoC's evidence-based GET_SN limit. */
static const uint8_t response_53_value_33[] = {
    45,0,0,0, 5,0,0,0, 4,0,0,0, 33,0,0,0, 0,0,0,0,
    1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,
    18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33
};
/* Independent Python fixture:
 * struct.pack('<IIIII',36,5,5,24,0) + b'VER-1.2.3-ABCDEF-1234567'.
 * The 24-byte printable value is synthetic; no device version is recorded. */
static const uint8_t response_44_version_24[] = {
    36,0,0,0, 5,0,0,0, 5,0,0,0, 24,0,0,0, 0,0,0,0,
    'V','E','R','-','1','.','2','.','3','-','A','B',
    'C','D','E','F','-','1','2','3','4','5','6','7'
};
/* Independent Python fixture:
 * struct.pack('<IIIII',36,5,5,24,0) + bytes(range(0xA0,0xB8)). */
static const uint8_t response_44_version_binary_24[] = {
    36,0,0,0, 5,0,0,0, 5,0,0,0, 24,0,0,0, 0,0,0,0,
    0xA0,0xA1,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,
    0xA8,0xA9,0xAA,0xAB,0xAC,0xAD,0xAE,0xAF,
    0xB0,0xB1,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7
};
/* Independent Python fixture:
 * struct.pack('<IIIII',37,5,5,25,0) + bytes(range(1,26)). */
static const uint8_t response_45_version_25[] = {
    37,0,0,0, 5,0,0,0, 5,0,0,0, 25,0,0,0, 0,0,0,0,
    1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25
};
static const uint8_t slave_header[] = {
    0,0x41,0x21,0,1,0,23,0,0xfe,0xdc,0xba,0x98,0x76,0x54,0x32,0x10
};
/* Independent full headers following the pinned little-endian field map. */
static const uint8_t phase3_header[] = {
    0,0x30,0x04,0,0x34,0x12,0,0,0xfe,0xdc,0xba,0x98,0x76,0x54,0x32,0x10
};
static const uint8_t phase4_header[] = {
    0,0x41,0x04,0,1,0,8,0,0xfe,0xdc,0xba,0x98,0x76,0x54,0x32,0x10
};
/* Independent Python fixtures (struct.pack('<IIII', ...), followed by the
 * documented fixed-offset fields). No packet expectations use production
 * encoder helpers. */
static const uint8_t station_mode_packet[] = {
    9,0,0,0, 4,0,0,0, 1,0,0,0, 1,0,0,0, 1
};
static const uint8_t scan_packet[] = {
    8,0,0,0, 4,0,0,0, 6,0,0,0, 0,0,0,0
};
static const uint8_t join_packet_wpa2[108] = {
    [0]=100, [4]=4, [8]=7, [12]=92,
    [16]=4, [18]=64, [20]=1, [28]=6, [32]=4,
    [33]='T', [34]='E', [35]='S', [36]='T',
    [76]='1', [77]='2', [78]='3', [79]='4',
    [80]='5', [81]='6', [82]='7', [83]='8'
};
static const uint8_t callback_connected[] = {
    12,0,0,0, 6,0,0,0, 1,0,0,0, 0,0,0,0, 0,0,0,0
};
static const uint8_t callback_connect_failed[] = {
    12,0,0,0, 6,0,0,0, 2,0,0,0, 0,0,0,0, 7,0,0,0
};
static const uint8_t callback_disconnected[] = {
    12,0,0,0, 6,0,0,0, 3,0,0,0, 0,0,0,0, 0,0,0,0
};
static const uint8_t callback_scan_done[] = {
    12,0,0,0, 6,0,0,0, 10,0,0,0, 0,0,0,0, 0,0,0,0
};
static const uint8_t callback_scan_ap[80] = {
    [0]=72, [4]=6, [8]=9, [12]=60,
    [20]=4, [22]=64, [24]=1, [32]=6, [34]=0xD6, [35]=0xFF,
    [36]=4, [37]='T', [38]='E', [39]='S', [40]='T'
};
/* Python fixture: pack('<IIIII',136,6,9,124,0) + the 60-byte
 * rt_wlan_info prefix used above + bytes(64). The 144-byte transport packet
 * is structurally consistent; trailing scan bytes are deliberately opaque. */
static const uint8_t callback_scan_extended_144[144] = {
    [0]=136, [4]=6, [8]=9, [12]=124,
    [20]=4, [22]=64, [24]=1, [32]=6, [34]=0xD6, [35]=0xFF,
    [36]=4, [37]='T', [38]='E', [39]='S', [40]='T'
};
/* Exact hardware-reported 16-byte phase-4 header, interpreted using the
 * pinned spi_slave_response field map and independent little-endian decode. */
static const uint8_t hardware_scan_header[16] = {
    0x00,0x40,0x31,0x00,0xA2,0x02,0x90,0x00,
    0xFE,0xDC,0xBA,0x98,0x76,0x54,0x32,0x10
};
static const uint8_t callback_unknown[] = {
    12,0,0,0, 6,0,0,0, 0x55,0,0,0, 0,0,0,0, 0,0,0,0
};
static uint8_t tx[RW_PACKET_SIZE], rx[RW_PACKET_SIZE];
static void test_header_and_command_golden_bytes(void)
{
    uint8_t actual[16];
    Rw_Header(actual,1,0x1234,16);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(header,actual,16);
    const uint8_t request[] = {8,0,0,0,4,0,0,0,4,0,0,0,0,0,0,0};
    TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,RW_CMD_SN));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(request,tx,16);
    for (unsigned i=16;i<RW_PACKET_SIZE;++i) TEST_ASSERT_EQUAL_UINT8(0,tx[i]);
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_Command(tx,7)); /* JOIN excluded */
}
static void test_station_mode_and_scan_wire_packets(void)
{
    size_t length=0U;
    memset(tx,0xA5,sizeof(tx));
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_EncodeSetStationMode(tx,sizeof(tx),&length));
    TEST_ASSERT_EQUAL_UINT(sizeof(station_mode_packet),length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(station_mode_packet,tx,length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(((const uint8_t[]){0,0,0}),tx+length,3U);
    memset(tx,0xA5,sizeof(tx));
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_EncodeSetStationMode(tx,19U,&length));
    TEST_ASSERT_EQUAL_HEX8(0xA5,tx[0]);
    TEST_ASSERT_EQUAL(RW_OK,Rw_EncodeScan(tx,sizeof(tx),&length));
    TEST_ASSERT_EQUAL_UINT(sizeof(scan_packet),length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(scan_packet,tx,length);
}
static void test_join_wpa2_packet_matches_fixed_92_byte_abi_fixture(void)
{
    static const uint8_t ssid[]={'T','E','S','T'};
    static const uint8_t password[]="12345678";
    size_t length=0U;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),
                      RW_WIFI_SECURITY_WPA2_AES_PSK,6U,password,
                      sizeof(password)-1U,&length));
    TEST_ASSERT_EQUAL_UINT(sizeof(join_packet_wpa2),length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(join_packet_wpa2,tx,length);
}
static void test_join_limits_authentication_and_no_partial_output(void)
{
    static const uint8_t ssid[]={'X'};
    static const uint8_t valid_password[]="12345678";
    static const uint8_t long_password[32]={
        '1','2','3','4','5','6','7','8','9','0','1','2','3','4','5','6',
        '7','8','9','0','1','2','3','4','5','6','7','8','9','0','1','2'
    };
    uint8_t canary[RW_PACKET_SIZE];
    size_t length=999U;
    memset(canary,0xA5,sizeof(canary));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),6U,0U,
                      valid_password,sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),
                      RW_WIFI_SECURITY_OPEN,0U,valid_password,
                      sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),
                      RW_WIFI_SECURITY_WPA2_AES_PSK,0U,valid_password,7U,
                      &length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),
                      RW_WIFI_SECURITY_WPA2_AES_PSK,0U,long_password,
                      sizeof(long_password),&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,0U,RW_WIFI_SECURITY_OPEN,0U,
                      NULL,0U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_EncodeJoin(canary,107U,ssid,sizeof(ssid),
                      RW_WIFI_SECURITY_WPA2_AES_PSK,0U,valid_password,
                      sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL_UINT(999U,length);
    for (size_t i=0U;i<sizeof(canary);++i)
        TEST_ASSERT_EQUAL_HEX8(0xA5,canary[i]);
}
static void test_join_31_byte_password_is_terminated_in_fixed_field(void)
{
    static const uint8_t ssid[]={'S'};
    uint8_t password[31];
    size_t length=0U;
    memset(password,'p',sizeof(password));
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),
                      RW_WIFI_SECURITY_WPA2_AES_PSK,0U,password,
                      sizeof(password),&length));
    TEST_ASSERT_EQUAL_UINT(108U,length);
    TEST_ASSERT_EQUAL_UINT8(1,tx[32]);
    TEST_ASSERT_EQUAL_UINT8('S',tx[33]);
    TEST_ASSERT_EQUAL_UINT8(0,tx[34]);
    TEST_ASSERT_EQUAL_UINT8('p',tx[76]);
    TEST_ASSERT_EQUAL_UINT8('p',tx[106]);
    TEST_ASSERT_EQUAL_UINT8(0,tx[107]);
}
static void test_callbacks_validate_station_events_and_unknown_ids(void)
{
    RwCallback callback;
    RwWifiState state=RW_WIFI_STATE_STATION;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_connected,
                      sizeof(callback_connected),&callback));
    TEST_ASSERT_EQUAL(RW_CALLBACK_CONNECTED,callback.kind);
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_ASSOCIATING,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiApplyCallback(&state,&callback));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);

    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_connect_failed,
                      sizeof(callback_connect_failed),&callback));
    TEST_ASSERT_EQUAL_UINT(7,callback.remote_result);
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiApplyCallback(&state,&callback));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_FAULT,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_disconnected,
                      sizeof(callback_disconnected),&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiApplyCallback(&state,&callback));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_DISCONNECTED,state);

    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_unknown,
                      sizeof(callback_unknown),&callback));
    TEST_ASSERT_EQUAL(RW_CALLBACK_UNKNOWN,callback.kind);
    state=RW_WIFI_STATE_STATION;
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_WifiApplyCallback(&state,&callback));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_STATION,state);
    Rw_WifiAssociationTimeout(&state);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_STATION,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    Rw_WifiAssociationTimeout(&state);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_FAULT,state);
}
static void test_scan_callback_parses_only_bounded_non_sensitive_fields(void)
{
    RwCallback callback;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_ap,
                      sizeof(callback_scan_ap),&callback));
    TEST_ASSERT_EQUAL(RW_CALLBACK_SCAN_AP,callback.kind);
    TEST_ASSERT_EQUAL_UINT(RW_WLAN_EVENT_SCAN_REPORT,callback.event_id);
    TEST_ASSERT_EQUAL_UINT(RW_WIFI_SECURITY_WPA2_AES_PSK,callback.security);
    TEST_ASSERT_EQUAL_UINT(RW_WIFI_BAND_2_4_GHZ,callback.band);
    TEST_ASSERT_EQUAL_INT16(6,callback.channel);
    TEST_ASSERT_EQUAL_INT16(-42,callback.rssi);
    TEST_ASSERT_EQUAL_UINT(4,callback.ssid_length);
}
static void test_hardware_scan_header_fields_and_sequence_rule(void)
{
    RwSlaveHeader header_view;
    RwHeaderInspection inspection;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ParseHeader(hardware_scan_header,4U,674U,&header_view));
    TEST_ASSERT_EQUAL_UINT16(144,header_view.length);
    TEST_ASSERT_EQUAL_UINT8(0,header_view.ready);
    TEST_ASSERT_EQUAL_UINT8(3,header_view.pending);
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_InspectHeader(hardware_scan_header,674U,&inspection));
    TEST_ASSERT_EQUAL_UINT(4,inspection.phase_type);
    TEST_ASSERT_EQUAL_UINT16(674,inspection.sequence);
    TEST_ASSERT_EQUAL_UINT16(144,inspection.length);
    TEST_ASSERT_EQUAL_UINT8(1,inspection.rx_buffers);
    TEST_ASSERT_EQUAL_UINT8(3,inspection.tx_buffers);
    TEST_ASSERT_EQUAL_HEX32(0x98BADCFE,inspection.magic1);
    TEST_ASSERT_EQUAL_HEX32(0x10325476,inspection.magic2);
    TEST_ASSERT_EQUAL(RW_BAD_SEQUENCE,
        Rw_ParseHeader(hardware_scan_header,4U,673U,&header_view));
}
static void test_scan_callback_80_byte_fixture_metadata(void)
{
    RwCallback callback;
    RwPacketDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ParseCallbackEx(callback_scan_ap,sizeof(callback_scan_ap),
                           &callback,&diag));
    TEST_ASSERT_EQUAL_UINT(80,diag.received_length);
    TEST_ASSERT_EQUAL_UINT(72,diag.data_length);
    TEST_ASSERT_EQUAL_UINT(6,diag.data_type);
    TEST_ASSERT_EQUAL_UINT(RW_WLAN_EVENT_SCAN_REPORT,diag.event_id);
    TEST_ASSERT_EQUAL_UINT(60,diag.value_length);
    TEST_ASSERT_EQUAL_UINT(0,diag.scan_extra_length);
    TEST_ASSERT_EQUAL_UINT(RW_DIAG_NONE,diag.reason);
}
static void test_structurally_valid_144_byte_scan_record_uses_fixed_info_prefix(void)
{
    RwCallback callback;
    RwPacketDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ParseCallbackEx(callback_scan_extended_144,
                           sizeof(callback_scan_extended_144),
                           &callback,&diag));
    TEST_ASSERT_EQUAL_UINT(144,diag.received_length);
    TEST_ASSERT_EQUAL_UINT(136,diag.data_length);
    TEST_ASSERT_EQUAL_UINT(6,diag.data_type);
    TEST_ASSERT_EQUAL_UINT(RW_WLAN_EVENT_SCAN_REPORT,diag.event_id);
    TEST_ASSERT_EQUAL_UINT(124,diag.value_length);
    TEST_ASSERT_EQUAL_UINT(64,diag.scan_extra_length);
    TEST_ASSERT_EQUAL_UINT(4,callback.ssid_length);
    TEST_ASSERT_EQUAL_UINT(RW_DIAG_NONE,diag.reason);
}
static void test_malformed_callback_lengths_and_ssid_are_rejected(void)
{
    uint8_t packet[sizeof(callback_scan_ap)];
    RwCallback callback;
    RwPacketDiagnostics diag;
    memcpy(packet,callback_scan_ap,sizeof(packet));
    packet[0]=71U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_ParseCallbackEx(packet,sizeof(packet),
                      &callback,&diag));
    TEST_ASSERT_EQUAL(RW_DIAG_OUTER_LENGTH,diag.reason);
    memcpy(packet,callback_scan_ap,sizeof(packet));
    packet[12]=59U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_ParseCallbackEx(packet,sizeof(packet),
                      &callback,&diag));
    TEST_ASSERT_EQUAL(RW_DIAG_NESTED_LENGTH,diag.reason);
    memcpy(packet,callback_scan_ap,sizeof(packet));
    packet[36]=33U;
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,Rw_ParseCallbackEx(packet,sizeof(packet),
                      &callback,&diag));
    TEST_ASSERT_EQUAL(RW_DIAG_SCAN_SSID_LENGTH,diag.reason);

    /* Exact outer and nested lengths, but shorter than the known 60-byte
     * rt_wlan_info prefix, is rejected before reading its fields. */
    uint8_t short_scan[79];
    memcpy(short_scan,callback_scan_ap,sizeof(short_scan));
    short_scan[0]=71U;
    short_scan[12]=59U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_ParseCallbackEx(short_scan,
                      sizeof(short_scan),&callback,&diag));
    TEST_ASSERT_EQUAL(RW_DIAG_SCAN_RECORD_SHORT,diag.reason);
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ParseCallback(callback_connected,sizeof(callback_connected),NULL));
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,
        Rw_ParseCallback(response,sizeof(response),&callback));
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_ParseCallbackEx(response,sizeof(response),
                      &callback,&diag));
    TEST_ASSERT_EQUAL_UINT(5,diag.data_type);
    TEST_ASSERT_EQUAL(RW_DIAG_UNSUPPORTED_TYPE,diag.reason);
}
static void test_scan_summary_caps_ap_count_and_marks_completion(void)
{
    RwCallback callback;
    RwScanSummary summary;
    Rw_ScanSummaryReset(&summary);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_ap,
                      sizeof(callback_scan_ap),&callback));
    for (unsigned i=0U;i<RW_WIFI_SCAN_MAX_APS+2U;++i)
        TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL_UINT(RW_WIFI_SCAN_MAX_APS,summary.ap_count);
    TEST_ASSERT_EQUAL_UINT(1,summary.overflow);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_done,
                      sizeof(callback_scan_done),&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL_UINT(1,summary.complete);
}
static void test_multiple_queued_callbacks_and_bounded_drain_budget(void)
{
    RwCallback callback;
    RwScanSummary summary;
    Rw_ScanSummaryReset(&summary);
    TEST_ASSERT_EQUAL_UINT8(0,Rw_ScanDrainBudget(0));
    TEST_ASSERT_EQUAL_UINT8(RW007_SCAN_DRAIN_MAX_PER_BURST,
                            Rw_ScanDrainBudget(1));
    TEST_ASSERT_EQUAL_UINT8(RW007_SCAN_DRAIN_MAX_PER_BURST,
                            Rw_ScanDrainBudget(3));
    TEST_ASSERT_EQUAL_UINT8(RW007_SCAN_DRAIN_MAX_PER_BURST,
                            Rw_ScanDrainBudget(15));
    TEST_ASSERT_EQUAL_UINT8(0,Rw_ScanDrainBudget(16));

    /* Model multiple packets in one bounded drain burst. Event callbacks have
     * no sequence field; each containing phase-4 exchange is sequence-checked. */
    const uint8_t *const packets[] = {
        callback_scan_ap, callback_scan_ap, callback_scan_done
    };
    const size_t lengths[] = {
        sizeof(callback_scan_ap), sizeof(callback_scan_ap),
        sizeof(callback_scan_done)
    };
    for (size_t i=0U;i<sizeof(packets)/sizeof(packets[0]);++i) {
        const uint8_t *packet = packets[i];
        size_t length = lengths[i];
        TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(packet,length,&callback));
        TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    }
    TEST_ASSERT_EQUAL_UINT(2,summary.ap_count);
    TEST_ASSERT_EQUAL_UINT(1,summary.complete);
}
static void test_unknown_packet_type_is_reported_without_callback_reads(void)
{
    uint8_t packet[sizeof(response)];
    RwCallback callback;
    RwPacketDiagnostics diag;
    memcpy(packet,response,sizeof(packet));
    packet[4]=99U;
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_ParseCallbackEx(packet,sizeof(packet),
                      &callback,&diag));
    TEST_ASSERT_EQUAL_UINT(99,diag.data_type);
    TEST_ASSERT_EQUAL(RW_DIAG_UNSUPPORTED_TYPE,diag.reason);
    TEST_ASSERT_EQUAL_HEX8(RW_PACKET_FIELD_DATA_LENGTH|RW_PACKET_FIELD_DATA_TYPE,
                           diag.parsed_fields);
    TEST_ASSERT_EQUAL_UINT(0,diag.event_id);

    /* data_len=11 is too short for callback cmd/len/result metadata. */
    const uint8_t short_envelope[19] = {
        11,0,0,0, 6,0,0,0, 9,0,0,0, 0,0,0
    };
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_ParseCallbackEx(short_envelope,sizeof(short_envelope),
                           &callback,&diag));
    TEST_ASSERT_EQUAL(RW_DIAG_CALLBACK_ENVELOPE,diag.reason);
    TEST_ASSERT_EQUAL_HEX8(RW_PACKET_FIELD_DATA_LENGTH|
                           RW_PACKET_FIELD_DATA_TYPE,diag.parsed_fields);
}
static void test_header_validation(void)
{
    uint8_t h[16]; RwSlaveHeader parsed;
    memcpy(h,slave_header,16);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseHeader(h,4,1,&parsed));
    TEST_ASSERT_EQUAL_UINT16(23,parsed.length);
    TEST_ASSERT_EQUAL_UINT8(2,parsed.pending);
    TEST_ASSERT_EQUAL(RW_BAD_SEQUENCE,Rw_ParseHeader(h,4,2,&parsed));
    TEST_ASSERT_EQUAL(RW_BAD_HEADER,Rw_ParseHeader(h,3,1,&parsed));
    h[8]=0; TEST_ASSERT_EQUAL(RW_BAD_HEADER,Rw_ParseHeader(h,4,1,&parsed));
    memcpy(h,slave_header,16); h[6]=0xf9;h[7]=5;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_ParseHeader(h,4,1,&parsed));
    h[6]=0xf8;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseHeader(h,4,1,&parsed));
    h[6]=1;h[7]=0;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_ParseHeader(h,4,1,&parsed));
}
static void test_phase_one_sequence_and_wrap(void)
{
    uint8_t h[16]; RwSlaveHeader parsed;
    memcpy(h,slave_header,16);h[1]=0x31;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseHeader(h,3,900,&parsed));
    TEST_ASSERT_EQUAL_UINT16(1,Rw_NextSequence(0));
    TEST_ASSERT_EQUAL_UINT16(65533,Rw_NextSequence(65532));
    TEST_ASSERT_EQUAL_UINT16(1,Rw_NextSequence(65533));
    TEST_ASSERT_EQUAL_UINT16(1,Rw_NextSequence(65535));
}
static void test_response_validation(void)
{
    uint8_t p[sizeof(response)], value[4]={0}; size_t n;
    memcpy(p,response,sizeof(p));
    TEST_ASSERT_EQUAL(RW_OK,Rw_Response(p,sizeof(p),4,value,3,&n));
    TEST_ASSERT_EQUAL_UINT(3,n); TEST_ASSERT_EQUAL_STRING("ABC",(char *)value);
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_Response(p,sizeof(p),4,value,2,&n));
    TEST_ASSERT_EQUAL_UINT(0,n);
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_Response(p,sizeof(p),5,value,4,&n));
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_Response(p,7,4,value,4,&n));
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_Response(p,sizeof(p)-1,4,value,4,&n));
    p[12]=4;TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_Response(p,sizeof(p),4,value,4,&n));
    p[12]=3;p[16]=0xff;
    TEST_ASSERT_EQUAL(RW_REMOTE_ERROR,Rw_Response(p,sizeof(p),4,value,4,&n));
    p[16]=0;p[4]=99;
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,Rw_Response(p,sizeof(p),4,value,4,&n));
    p[4]=6;TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_Response(p,sizeof(p),4,value,4,&n));
}
static void test_response_52_byte_get_sn_accepts_exact_capacity_binary(void)
{
    uint8_t value[RW_CMD_SN_MAX_VALUE_SIZE];
    memset(value,0xA5,sizeof(value));
    size_t n=999U;
    RwResponseDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ResponseEx(response_52_value_32,sizeof(response_52_value_32),
                      RW_CMD_SN,value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL_UINT(RW_CMD_SN_MAX_VALUE_SIZE,n);
    TEST_ASSERT_EQUAL_UINT(52,diag.received_length);
    TEST_ASSERT_EQUAL_UINT(RW_CMD_SN_MAX_VALUE_SIZE,diag.destination_capacity);
    TEST_ASSERT_EQUAL_UINT(44,diag.declared_outer_length);
    TEST_ASSERT_EQUAL_UINT(32,diag.nested_value_length);
    TEST_ASSERT_EQUAL_UINT(5,diag.response_type);
    TEST_ASSERT_EQUAL_UINT(RW_CMD_SN,diag.command_id);
    TEST_ASSERT_EQUAL_UINT(0,diag.remote_result);
    TEST_ASSERT_EQUAL_HEX8(0x1F,diag.parsed_fields);
    TEST_ASSERT_EQUAL(RW_RESP_LEN_NONE,diag.length_reason);
    TEST_ASSERT_EQUAL_MEMORY(response_52_value_32+20,value,sizeof(value));
    TEST_ASSERT_NULL(memchr(value,0,sizeof(value)));
}
static void test_response_52_byte_get_sn_rejects_31_byte_capacity(void)
{
    uint8_t value[RW_CMD_SN_MAX_VALUE_SIZE-1U];
    memset(value,0xA5,sizeof(value));
    size_t n=999U;
    RwResponseDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(response_52_value_32,sizeof(response_52_value_32),
                      RW_CMD_SN,value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL_UINT(0,n);
    TEST_ASSERT_EQUAL_UINT(RW_RESP_LEN_CALLER_CAPACITY,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT(RW_CMD_SN_MAX_VALUE_SIZE-1U,
                           diag.destination_capacity);
    for (size_t i=0;i<sizeof(value);++i)
        TEST_ASSERT_EQUAL_HEX8(0xA5,value[i]);
}
static void test_get_sn_value_above_command_maximum_is_rejected(void)
{
    uint8_t value[RW_CMD_SN_MAX_VALUE_SIZE+1U];
    memset(value,0x5A,sizeof(value));
    size_t n=999U;
    RwResponseDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(response_53_value_33,sizeof(response_53_value_33),
                      RW_CMD_SN,value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL_UINT(0,n);
    TEST_ASSERT_EQUAL(RW_RESP_LEN_COMMAND_MAXIMUM,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT(33,diag.nested_value_length);
    TEST_ASSERT_EQUAL_HEX8(0x1F,diag.parsed_fields);
    for (size_t i=0;i<sizeof(value);++i)
        TEST_ASSERT_EQUAL_HEX8(0x5A,value[i]);
}
static void test_get_vsr_24_byte_value_accepts_exact_capacity(void)
{
    uint8_t value[RW_CMD_VERSION_MAX_VALUE_SIZE];
    size_t n=999U;
    RwResponseDiagnostics diag;
    memset(value,0xA5,sizeof(value));
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ResponseEx(response_44_version_24,sizeof(response_44_version_24),
                      RW_CMD_VERSION,value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL_UINT(RW_CMD_VERSION_MAX_VALUE_SIZE,n);
    TEST_ASSERT_EQUAL_UINT(44,diag.received_length);
    TEST_ASSERT_EQUAL_UINT(36,diag.declared_outer_length);
    TEST_ASSERT_EQUAL_UINT(24,diag.nested_value_length);
    TEST_ASSERT_EQUAL_UINT(RW_CMD_VERSION,diag.command_id);
    TEST_ASSERT_EQUAL(RW_RESP_LEN_NONE,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(response_44_version_24+20,value,sizeof(value));
    TEST_ASSERT_TRUE(Rw_VersionTextValid(value,n));
    TEST_ASSERT_NULL(memchr(value,0,sizeof(value)));
}
static void test_get_vsr_23_byte_destination_rejects_without_partial_copy(void)
{
    uint8_t guarded[25];
    size_t n=999U;
    RwResponseDiagnostics diag;
    memset(guarded,0xA5,sizeof(guarded));
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(response_44_version_24,sizeof(response_44_version_24),
                      RW_CMD_VERSION,guarded+1U,23U,&n,&diag));
    TEST_ASSERT_EQUAL_UINT(0,n);
    TEST_ASSERT_EQUAL(RW_RESP_LEN_CALLER_CAPACITY,diag.length_reason);
    TEST_ASSERT_EQUAL_HEX8(0xA5,guarded[0]);
    TEST_ASSERT_EQUAL_HEX8(0xA5,guarded[24]);
    for (size_t i=1U;i<24U;++i) TEST_ASSERT_EQUAL_HEX8(0xA5,guarded[i]);
}
static void test_get_vsr_25_byte_value_rejects_command_maximum(void)
{
    uint8_t value[32];
    size_t n=999U;
    RwResponseDiagnostics diag;
    memset(value,0x5A,sizeof(value));
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(response_45_version_25,sizeof(response_45_version_25),
                      RW_CMD_VERSION,value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL_UINT(0,n);
    TEST_ASSERT_EQUAL(RW_RESP_LEN_COMMAND_MAXIMUM,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT(25,diag.nested_value_length);
    for (size_t i=0U;i<sizeof(value);++i) TEST_ASSERT_EQUAL_HEX8(0x5A,value[i]);
}
static void test_get_vsr_binary_value_is_length_delimited_and_text_rejected(void)
{
    uint8_t value[RW_CMD_VERSION_MAX_VALUE_SIZE];
    size_t n=0U;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_Response(response_44_version_binary_24,
                    sizeof(response_44_version_binary_24),RW_CMD_VERSION,
                    value,sizeof(value),&n));
    TEST_ASSERT_EQUAL_UINT(24,n);
    TEST_ASSERT_NULL(memchr(value,0,n));
    TEST_ASSERT_FALSE(Rw_VersionTextValid(value,n));
}
static void test_get_vsr_outer_and_nested_length_mismatch_copy_nothing(void)
{
    uint8_t p[sizeof(response_44_version_24)];
    uint8_t guarded[26];
    size_t n=999U;
    RwResponseDiagnostics diag;
    memset(guarded,0xC3,sizeof(guarded));
    memcpy(p,response_44_version_24,sizeof(p));
    p[0]=37U; /* Actual outer payload is 36 bytes. */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(p,sizeof(p),RW_CMD_VERSION,guarded+1U,24U,&n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_OUTER_MISMATCH,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT(0,n);
    TEST_ASSERT_EQUAL_HEX8(0xC3,guarded[0]);
    TEST_ASSERT_EQUAL_HEX8(0xC3,guarded[25]);
    for (size_t i=1U;i<25U;++i) TEST_ASSERT_EQUAL_HEX8(0xC3,guarded[i]);

    memcpy(p,response_44_version_24,sizeof(p));
    p[12]=23U; /* Nested value length no longer matches outer length. */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(p,sizeof(p),RW_CMD_VERSION,guarded+1U,24U,&n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_NESTED_MISMATCH,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT(0,n);
    for (size_t i=0U;i<sizeof(guarded);++i) TEST_ASSERT_EQUAL_HEX8(0xC3,guarded[i]);
}
static void test_version_text_checks_complete_length_and_optional_terminator(void)
{
    static const uint8_t printable[] = "FW 1.2.3";
    static const uint8_t printable_with_nul[] = {'F','W',' ','1','.','2','.','3',0};
    static const uint8_t embedded_nul[] = {'F','W',0,'X'};
    static const uint8_t bytes_after_nul[] = {'F','W',0,0xFF};
    TEST_ASSERT_TRUE(Rw_VersionTextValid(printable,sizeof(printable)-1U));
    TEST_ASSERT_TRUE(Rw_VersionTextValid(printable_with_nul,sizeof(printable_with_nul)));
    TEST_ASSERT_FALSE(Rw_VersionTextValid(embedded_nul,sizeof(embedded_nul)));
    TEST_ASSERT_FALSE(Rw_VersionTextValid(bytes_after_nul,sizeof(bytes_after_nul)));
    TEST_ASSERT_FALSE(Rw_VersionTextValid(printable,0U));
    TEST_ASSERT_FALSE(Rw_VersionTextValid(NULL,sizeof(printable)-1U));
}
static void test_response_diagnostic_outer_length_failures(void)
{
    uint8_t p[sizeof(response)];
    uint8_t value[8]={0};
    size_t n=999U;
    RwResponseDiagnostics diag;
    memcpy(p,response,sizeof(p));
    p[0]=16U; /* actual packet has 15 outer bytes */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(p,sizeof(p),RW_CMD_SN,value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_OUTER_MISMATCH,diag.length_reason);
    TEST_ASSERT_EQUAL_HEX8(RW_RESP_FIELD_OUTER_LENGTH|RW_RESP_FIELD_TYPE,
                           diag.parsed_fields);
    TEST_ASSERT_EQUAL_UINT(16,diag.declared_outer_length);
    TEST_ASSERT_EQUAL_UINT(0,n);

    memcpy(p,response,sizeof(p));
    p[0]=0xF1U; p[1]=0x05U; /* 1521 exceeds max outer payload 1520 */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(p,sizeof(p),RW_CMD_SN,value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_OUTER_TOO_LARGE,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT(1521,diag.declared_outer_length);
}
static void test_response_diagnostic_nested_and_minimum_lengths(void)
{
    uint8_t p[sizeof(response)];
    uint8_t value[8]={0};
    size_t n=999U;
    RwResponseDiagnostics diag;
    memcpy(p,response,sizeof(p));
    p[12]=4U; /* nested value count no longer matches 3 payload bytes */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(p,sizeof(p),RW_CMD_SN,value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_NESTED_MISMATCH,diag.length_reason);
    TEST_ASSERT_EQUAL_HEX8(0x1F,diag.parsed_fields);
    TEST_ASSERT_EQUAL_UINT(4,diag.nested_value_length);
    TEST_ASSERT_EQUAL_UINT(0,n);

    /* 19 actual bytes, outer payload 11: result field at p+16 is incomplete.
     * Parser must stop before reading command/count/result at nested offsets. */
    const uint8_t short_packet[19]={
        11,0,0,0, 5,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0
    };
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_ResponseEx(short_packet,sizeof(short_packet),RW_CMD_INIT,
                      value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_RESPONSE_TOO_SHORT,diag.length_reason);
    TEST_ASSERT_EQUAL_HEX8(RW_RESP_FIELD_OUTER_LENGTH|RW_RESP_FIELD_TYPE,
                           diag.parsed_fields);
    TEST_ASSERT_EQUAL_UINT(0,diag.command_id);
    TEST_ASSERT_EQUAL_UINT(0,diag.remote_result);
    TEST_ASSERT_EQUAL_UINT(0,n);
}
static void test_response_diagnostic_valid_and_exact_capacity(void)
{
    uint8_t value[3]={0};
    size_t n=999U;
    RwResponseDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ResponseEx(response,sizeof(response),RW_CMD_SN,value,sizeof(value),
                      &n,&diag));
    TEST_ASSERT_EQUAL_UINT(3,n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("ABC",value,3);
    TEST_ASSERT_EQUAL(RW_RESP_LEN_NONE,diag.length_reason);
    TEST_ASSERT_EQUAL_HEX8(0x1F,diag.parsed_fields);

    /* A cap equal to the three-byte value length is accepted exactly. */
    memset(value,0,sizeof(value)); n=999U;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ResponseEx(response,sizeof(response),RW_CMD_SN,value,3U,&n,&diag));
    TEST_ASSERT_EQUAL_UINT(3,n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("ABC",value,3);
}
static void test_response_diagnostic_unavailable_fields_and_zero_values(void)
{
    uint8_t value[1]={0};
    size_t n=999U;
    RwResponseDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(response,7U,RW_CMD_SN,value,sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_PACKET_TOO_SHORT,diag.length_reason);
    TEST_ASSERT_EQUAL_HEX8(0,diag.parsed_fields);
    TEST_ASSERT_EQUAL_UINT(7,diag.received_length);
    TEST_ASSERT_EQUAL_UINT(1,diag.destination_capacity);

    const uint8_t init_zero[] = {
        12,0,0,0, 5,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0
    };
    n=999U;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ResponseEx(init_zero,sizeof(init_zero),RW_CMD_INIT,NULL,0,&n,&diag));
    TEST_ASSERT_EQUAL_UINT(5,diag.response_type);
    TEST_ASSERT_EQUAL_UINT(0,diag.command_id);
    TEST_ASSERT_EQUAL_UINT(0,diag.nested_value_length);
    TEST_ASSERT_EQUAL_UINT(0,diag.remote_result);
    TEST_ASSERT_EQUAL_HEX8(0x1F,diag.parsed_fields);
    TEST_ASSERT_EQUAL(RW_RESP_LEN_NONE,diag.length_reason);
}
static void test_response_diagnostic_packet_bounds(void)
{
    uint8_t oversized[RW_PACKET_SIZE+1U]={0};
    uint8_t value[1]={0};
    size_t n=999U;
    RwResponseDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(oversized,sizeof(oversized),RW_CMD_SN,value,
                      sizeof(value),&n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_PACKET_TOO_LARGE,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT(sizeof(oversized),diag.received_length);
    TEST_ASSERT_EQUAL_HEX8(0,diag.parsed_fields);
    TEST_ASSERT_EQUAL_UINT(0,n);
}
static void test_response_diagnostic_null_arguments_are_safe(void)
{
    uint8_t value[4]={0xA5,0xA5,0xA5,0xA5};
    size_t n=999U;
    RwResponseDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(NULL,sizeof(response),RW_CMD_SN,value,sizeof(value),
                      &n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_NULL_PACKET,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT(0,n);
    TEST_ASSERT_EQUAL_HEX8(0,diag.parsed_fields);

    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(response,sizeof(response),RW_CMD_SN,value,sizeof(value),
                      NULL,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_NULL_LENGTH_OUTPUT,diag.length_reason);

    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ResponseEx(response,sizeof(response),RW_CMD_SN,NULL,sizeof(value),
                      &n,&diag));
    TEST_ASSERT_EQUAL(RW_RESP_LEN_NULL_DESTINATION,diag.length_reason);
    TEST_ASSERT_EQUAL_UINT(0,n);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(((uint8_t[]){0xA5,0xA5,0xA5,0xA5}),
                                 value,sizeof(value));
}
typedef struct {
    unsigned begins, ends, transfers, waits, clears, selected, delays;
    unsigned p1_count, p2_count, payload_count;
    unsigned fail_begin, fail_transfer, fail_wait;
    unsigned invalid_p3_count, bad_p4_sequence_count, invalid_p4_magic_count;
    unsigned not_ready, force_zero_length;
    size_t payload_size, rx_capacity;
    uint16_t advertised_length, phase1_seq[RW_MAX_ATTEMPTS];
    uint16_t phase2_seq[RW_MAX_ATTEMPTS];
    uint8_t payload_copy[RW_MAX_ATTEMPTS][16];
    uint32_t tick, irq, hal;
} Fake;
static RwStatus begin(void *p)
{
    Fake *f=p; ++f->begins;
    if (f->begins==f->fail_begin) return RW_BUS_BUSY;
    TEST_ASSERT_FALSE(f->selected); f->selected=1;return RW_OK;
}
static void end(void *p)
{
    Fake *f=p; TEST_ASSERT_TRUE(f->selected);f->selected=0;++f->ends;
}
static RwStatus transfer(void *p,const uint8_t *send,uint8_t *out,size_t n)
{
    Fake *f=p; ++f->transfers;
    TEST_ASSERT_TRUE(f->selected);
    if (f->transfers==f->fail_transfer) return RW_IO_ERROR;
    if (n == RW_HEADER_SIZE && (send[1] >> 4) == 1U) {
        unsigned i=f->p1_count++;
        TEST_ASSERT_TRUE(i < RW_MAX_ATTEMPTS);
        f->phase1_seq[i]=(uint16_t)(send[4] | ((uint16_t)send[5]<<8));
        TEST_ASSERT_EQUAL_UINT(1,send[1]>>4);
        memcpy(out,phase3_header,16);
        if (i < f->invalid_p3_count) out[8]=0;
    } else if (n == RW_HEADER_SIZE && (send[1] >> 4) == 2U) {
        unsigned i=f->p2_count++;
        TEST_ASSERT_TRUE(i < RW_MAX_ATTEMPTS);
        f->phase2_seq[i]=(uint16_t)(send[4] | ((uint16_t)send[5]<<8));
        TEST_ASSERT_EQUAL_UINT(16,n);
        TEST_ASSERT_EQUAL_UINT(2,send[1]>>4);
        memcpy(out,phase4_header,16);
        out[4]=send[4]; out[5]=send[5];
        if (i < f->bad_p4_sequence_count) out[4]++;
        uint16_t length = f->advertised_length != 0U ? f->advertised_length : 23U;
        out[6]=(uint8_t)length; out[7]=(uint8_t)(length>>8);
        if (f->force_zero_length) out[6]=out[7]=0U;
        if (f->not_ready) out[1]&=0xF0U;
        if (i < f->invalid_p4_magic_count) out[8]=0;
    } else {
        unsigned i=f->payload_count++;
        if (i < RW_MAX_ATTEMPTS)
            memcpy(f->payload_copy[i],send,n < 16U ? n : 16U);
        f->payload_size=n;
        memset(out,0,n);
        memcpy(out,response,n < sizeof(response) ? n : sizeof(response));
    }
    return RW_OK;
}
static void clear(void *p)
{
    Fake *f=p;TEST_ASSERT_TRUE(f->selected);++f->clears;
}
static RwStatus wait_irq(void *p,uint32_t ms)
{
    Fake *f=p;TEST_ASSERT_FALSE(f->selected);TEST_ASSERT_EQUAL_UINT(100,ms);
    return ++f->waits==f->fail_wait?RW_TIMEOUT:RW_OK;
}
static uint32_t fake_tick(void *p) { Fake *f=p; return ++f->tick; }
static uint32_t fake_irq(void *p) { Fake *f=p; return f->irq; }
static uint32_t fake_hal(void *p) { Fake *f=p; return f->hal; }
static void fake_delay(void *p) { Fake *f=p; TEST_ASSERT_FALSE(f->selected); ++f->delays; }
static RwIo make_io(Fake *f)
{
    RwIo io={f,begin,end,transfer,clear,wait_irq,fake_tick,fake_irq,fake_hal,fake_delay};
    return io;
}
static RwStatus run(Fake *f,uint16_t *n)
{
    RwIo io=make_io(f);RwTransport state={0};
    TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,4));
    return Rw_Exchange(&state,&io,tx,16,rx,sizeof(rx),n);
}
static void test_malformed_callback_is_parsed_after_transport_cleanup(void)
{
    Fake f={0};
    RwIo io=make_io(&f);
    RwTransport state={0};
    uint16_t received=0U;
    RwCallback callback;
    RwPacketDiagnostics diag;
    memset(tx,0,sizeof(tx));
    TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,0U,rx,sizeof(rx),
                                        &received));
    TEST_ASSERT_EQUAL_UINT(sizeof(response),received);
    TEST_ASSERT_EQUAL_UINT(f.begins,f.ends);
    TEST_ASSERT_FALSE(f.selected);
    rx[0]++; /* corrupt the already received outer data length */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ParseCallbackEx(rx,received,&callback,&diag));
    TEST_ASSERT_EQUAL(RW_DIAG_OUTER_LENGTH,diag.reason);
    TEST_ASSERT_EQUAL_UINT(f.begins,f.ends);
    TEST_ASSERT_FALSE(f.selected);
}
static void test_two_phase_transaction_alignment(void)
{
    Fake f={0};uint16_t n; RwTransport state={0}; RwIo io=make_io(&f);
    TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,4));
    TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,16,rx,sizeof(rx),&n));
    TEST_ASSERT_EQUAL_UINT(23,n);TEST_ASSERT_EQUAL_UINT(24,f.payload_size);
    TEST_ASSERT_EQUAL_UINT(2,f.ends);TEST_ASSERT_EQUAL_UINT(2,f.waits);
    TEST_ASSERT_EQUAL_UINT(1,f.clears); /* Never discard payload-completion IRQ. */
    TEST_ASSERT_FALSE(f.selected);TEST_ASSERT_EQUAL_UINT8_ARRAY(response,rx,23);
    TEST_ASSERT_EQUAL_UINT(1,f.phase1_seq[0]);
    TEST_ASSERT_EQUAL_UINT(1,f.phase2_seq[0]);
    TEST_ASSERT_EQUAL_UINT(1,state.trace.count);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(state.trace.attempts[0].tx_phase1,
                                  state.trace.attempts[0].tx_phase2,1);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(state.trace.attempts[0].tx_phase1+2,
                                  state.trace.attempts[0].tx_phase2+2,14);
    TEST_ASSERT_EQUAL_UINT8(0,state.trace.overflow);
}
static void test_transport_padded_lengths_51_52_53(void)
{
    const uint16_t advertised[]={51U,52U,53U};
    const size_t padded[]={52U,52U,56U};
    for (unsigned i=0;i<3U;++i) {
        Fake f={0};
        RwIo io=make_io(&f);
        RwTransport state={0};
        uint16_t received=0U;
        f.advertised_length=advertised[i];
        TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,RW_CMD_SN));
        TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,16U,rx,
                                             sizeof(rx),&received));
        TEST_ASSERT_EQUAL_UINT(advertised[i],received);
        TEST_ASSERT_EQUAL_UINT(padded[i],f.payload_size);
        TEST_ASSERT_EQUAL_UINT(1,f.payload_count);
        TEST_ASSERT_EQUAL_UINT(2,f.ends);
        TEST_ASSERT_FALSE(f.selected);
    }
}
static void test_response_length_capacity_boundaries(void)
{
    uint16_t n;
    Fake f={0};
    /* Zero response still clocks the outgoing command (16 bytes) only. */
    RwIo io=make_io(&f);RwTransport state={0};
    TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,4));
    f.force_zero_length=1;
    TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,16,rx,sizeof(rx),&n));
    TEST_ASSERT_EQUAL_UINT(0,n);
        TEST_ASSERT_EQUAL_UINT(16,f.payload_size); /* outgoing command only */

    /* 1528 is valid, aligned, and fits the real receive buffer exactly. */
    memset(&f,0,sizeof(f));f.advertised_length=1528;
    state=(RwTransport){0};
    TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,16,rx,sizeof(rx),&n));
    TEST_ASSERT_EQUAL_UINT(1528,n);
    TEST_ASSERT_EQUAL_UINT(1528,f.payload_size);

    /* 1529 and UINT16_MAX must fail before any data phase payload transfer. */
    const uint16_t invalid[]={1529,UINT16_MAX};
    for (unsigned i=0;i<2;++i) {
        memset(&f,0,sizeof(f));f.advertised_length=invalid[i];
        state=(RwTransport){0};n=999;
        TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_Exchange(&state,&io,tx,16,
            rx,sizeof(rx),&n));
        TEST_ASSERT_EQUAL_UINT(0,f.payload_size);
        TEST_ASSERT_EQUAL_UINT(6,f.transfers); /* three attempts, headers only */
        TEST_ASSERT_EQUAL_UINT(6,f.ends);TEST_ASSERT_FALSE(f.selected);
        TEST_ASSERT_EQUAL_UINT(0,n);
        TEST_ASSERT_EQUAL_UINT(0,state.pending);
    }
}
static void test_same_sequence_reused_after_phase4_sequence_mismatch(void)
{
    Fake f={0}; f.bad_p4_sequence_count=1;
    RwIo io=make_io(&f); RwTransport state={0}; uint16_t n=999;
    TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,4));
    TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,16,rx,sizeof(rx),&n));
    TEST_ASSERT_EQUAL_UINT(1,state.sequence);
    TEST_ASSERT_EQUAL_UINT(2,f.p1_count);
    TEST_ASSERT_EQUAL_UINT(2,f.p2_count);
    TEST_ASSERT_EQUAL_UINT(1,f.phase1_seq[0]);
    TEST_ASSERT_EQUAL_UINT(1,f.phase1_seq[1]);
    TEST_ASSERT_EQUAL_UINT(1,f.phase2_seq[0]);
    TEST_ASSERT_EQUAL_UINT(1,f.phase2_seq[1]);
    TEST_ASSERT_EQUAL_UINT(1,f.payload_count);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(tx,f.payload_copy[0],16);
    TEST_ASSERT_EQUAL_UINT(1,f.delays);
    TEST_ASSERT_EQUAL_UINT(2,state.trace.count);
    TEST_ASSERT_EQUAL(RW_BAD_SEQUENCE,state.trace.attempts[0].result);
    TEST_ASSERT_EQUAL(RW_OK,state.trace.attempts[1].result);
    TEST_ASSERT_FALSE(f.selected);
}
static void test_invalid_phase3_never_sends_phase2_and_stops_after_three(void)
{
    Fake f={0}; f.invalid_p3_count=RW_MAX_ATTEMPTS;
    RwIo io=make_io(&f); RwTransport state={0}; uint16_t n=999;
    TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,4));
    TEST_ASSERT_EQUAL(RW_BAD_HEADER,Rw_Exchange(&state,&io,tx,16,rx,sizeof(rx),&n));
    TEST_ASSERT_EQUAL_UINT(RW_MAX_ATTEMPTS,f.p1_count);
    TEST_ASSERT_EQUAL_UINT(0,f.p2_count);
    TEST_ASSERT_EQUAL_UINT(RW_MAX_ATTEMPTS,state.trace.count);
    TEST_ASSERT_EQUAL_UINT(RW_MAX_ATTEMPTS-1U,f.delays);
    TEST_ASSERT_EQUAL_UINT(0,n); TEST_ASSERT_FALSE(f.selected);
    TEST_ASSERT_EQUAL_UINT(f.begins,f.ends);
}
static void test_delayed_valid_phase3_retries_same_sequence(void)
{
    Fake f={0}; f.invalid_p3_count=1U;
    RwIo io=make_io(&f); RwTransport state={0}; uint16_t n=999;
    TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,4));
    TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,16,rx,sizeof(rx),&n));
    TEST_ASSERT_EQUAL_UINT(2,f.p1_count);
    TEST_ASSERT_EQUAL_UINT(1,f.p2_count);
    TEST_ASSERT_EQUAL_UINT(1,f.phase1_seq[0]);
    TEST_ASSERT_EQUAL_UINT(1,f.phase1_seq[1]);
    TEST_ASSERT_EQUAL_UINT(1,f.phase2_seq[0]);
    TEST_ASSERT_EQUAL(RW_BAD_HEADER,state.trace.attempts[0].result);
    TEST_ASSERT_EQUAL_UINT(0,state.trace.attempts[0].phase2_seen);
    TEST_ASSERT_EQUAL(RW_OK,state.trace.attempts[1].result);
    TEST_ASSERT_FALSE(f.selected);
}
static void test_phase3_irq_timeout_retries_same_sequence(void)
{
    Fake f={0}; f.fail_wait=1;
    RwIo io=make_io(&f); RwTransport state={0}; uint16_t n=999;
    TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,4));
    TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,16,rx,sizeof(rx),&n));
    TEST_ASSERT_EQUAL_UINT(2,f.p1_count); TEST_ASSERT_EQUAL_UINT(1,f.p2_count);
    TEST_ASSERT_EQUAL_UINT(1,f.phase1_seq[0]); TEST_ASSERT_EQUAL_UINT(1,f.phase1_seq[1]);
    TEST_ASSERT_EQUAL_UINT(1,f.phase2_seq[0]);
    TEST_ASSERT_EQUAL_UINT(1,state.trace.attempts[0].sequence);
    TEST_ASSERT_EQUAL(RW_TIMEOUT,state.trace.attempts[0].result);
    TEST_ASSERT_EQUAL_UINT(1,f.delays); TEST_ASSERT_FALSE(f.selected);
}
static void test_phase4_capacity_and_padded_length_protection(void)
{
    Fake f={0}; f.advertised_length=1527;
    RwIo io=make_io(&f); RwTransport state={0}; uint16_t n=999;
    TEST_ASSERT_EQUAL(RW_OK,Rw_Command(tx,4));
    TEST_ASSERT_EQUAL(RW_RX_TOO_SMALL,Rw_Exchange(&state,&io,tx,16,rx,1527,&n));
    TEST_ASSERT_EQUAL_UINT(0,f.payload_count);
    TEST_ASSERT_EQUAL_UINT(0,f.payload_size);
    TEST_ASSERT_EQUAL_UINT(2,f.transfers);
    TEST_ASSERT_EQUAL_UINT(2,f.ends); TEST_ASSERT_FALSE(f.selected);
}
static void test_transport_trace_overflow_is_explicit(void)
{
    RwTrace trace={0}; RwAttemptTrace attempt={0};
    for (unsigned i=0;i<RW_TRACE_CAPACITY;++i)
        TEST_ASSERT_EQUAL_UINT8(1,Rw_TraceAppend(&trace,&attempt));
    TEST_ASSERT_EQUAL_UINT8(0,Rw_TraceAppend(&trace,&attempt));
    TEST_ASSERT_EQUAL_UINT(RW_TRACE_CAPACITY,trace.count);
    TEST_ASSERT_EQUAL_UINT8(1,trace.overflow);
}
static void test_header_diagnostic_classification(void)
{
    uint8_t zero[16]={0}, invalid[16]={0}, valid[16];
    memcpy(valid,slave_header,sizeof(valid));
    valid[1]=0x31; /* phase-3 slave response to phase-1 master header */
    TEST_ASSERT_EQUAL(RW_HEADER_ALL_ZERO,Rw_ClassifyHeader(zero,1,1));
    TEST_ASSERT_EQUAL(RW_HEADER_NONZERO,Rw_ClassifyHeader(valid,1,1));
    memcpy(invalid,valid,sizeof(valid));invalid[8]=0;
    TEST_ASSERT_EQUAL(RW_HEADER_INVALID,Rw_ClassifyHeader(invalid,1,1));
}
static void test_full_phase3_header_inspection(void)
{
    RwHeaderInspection view;
    RwSlaveHeader parsed;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseHeader(phase3_header,3U,1U,&parsed));
    TEST_ASSERT_EQUAL(RW_OK,Rw_InspectHeader(phase3_header,1,&view));
    TEST_ASSERT_FALSE(view.all_zero);
    TEST_ASSERT_EQUAL_UINT(3,view.phase_type);
    TEST_ASSERT_EQUAL_UINT(0,view.flags);
    TEST_ASSERT_EQUAL_UINT(0,view.ready);
    TEST_ASSERT_EQUAL_UINT(4,view.rx_buffers);
    TEST_ASSERT_EQUAL_UINT(0,view.tx_buffers);
    TEST_ASSERT_EQUAL_UINT16(0x1234,view.sequence);
    TEST_ASSERT_EQUAL_UINT16(0,view.length);
    TEST_ASSERT_EQUAL_HEX32(0x98BADCFE,view.magic1);
    TEST_ASSERT_EQUAL_HEX32(0x10325476,view.magic2);
    TEST_ASSERT_EQUAL(RW_OK,view.phase3_status);
    TEST_ASSERT_EQUAL(RW_BAD_HEADER,view.phase4_status);
}
static void test_full_phase4_header_and_sequence_validation(void)
{
    RwHeaderInspection view;
    TEST_ASSERT_EQUAL(RW_OK,Rw_InspectHeader(phase4_header,1,&view));
    TEST_ASSERT_EQUAL_UINT(4,view.phase_type);
    TEST_ASSERT_EQUAL_UINT(1,view.ready);
    TEST_ASSERT_EQUAL_UINT16(1,view.sequence);
    TEST_ASSERT_EQUAL_UINT16(8,view.length);
    TEST_ASSERT_EQUAL(RW_BAD_HEADER,view.phase3_status);
    TEST_ASSERT_EQUAL(RW_OK,view.phase4_status);
    TEST_ASSERT_EQUAL(RW_OK,Rw_InspectHeader(phase4_header,2,&view));
    TEST_ASSERT_EQUAL(RW_BAD_SEQUENCE,view.phase4_status);
}
static void test_header_inspection_rejects_bad_magic_and_length(void)
{
    uint8_t malformed[16];
    RwHeaderInspection view;
    memcpy(malformed,phase4_header,sizeof(malformed));
    malformed[8] ^= 1U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_InspectHeader(malformed,1,&view));
    TEST_ASSERT_EQUAL(RW_BAD_HEADER,view.phase4_status);
    memcpy(malformed,phase4_header,sizeof(malformed));
    malformed[6]=0xF9; malformed[7]=0x05; /* independently specified 1529 */
    TEST_ASSERT_EQUAL(RW_OK,Rw_InspectHeader(malformed,1,&view));
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,view.phase4_status);
}
static void test_all_zero_header_inspection(void)
{
    uint8_t zero[16]={0};
    RwHeaderInspection view;
    TEST_ASSERT_EQUAL(RW_OK,Rw_InspectHeader(zero,1,&view));
    TEST_ASSERT_TRUE(view.all_zero);
    TEST_ASSERT_EQUAL(RW_BAD_HEADER,view.phase3_status);
    TEST_ASSERT_EQUAL(RW_BAD_HEADER,view.phase4_status);
}
static void test_complete_header_diagnostic_format(void)
{
    char text[48];
    static const char expected[] =
        "00 30 04 00 34 12 00 00 FE DC BA 98 76 54 32 10";
    TEST_ASSERT_EQUAL(RW_OK,Rw_FormatHeaderBytes(text,sizeof(text),phase3_header));
    TEST_ASSERT_EQUAL_STRING(expected,text);
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_FormatHeaderBytes(text,sizeof(text)-1U,phase3_header));
}
static void test_diagnostic_log_wait_is_bounded(void)
{
    TEST_ASSERT_EQUAL_UINT16(25,Rw_BoundedLogWaitMs(25,150));
    TEST_ASSERT_EQUAL_UINT16(150,Rw_BoundedLogWaitMs(150,150));
    TEST_ASSERT_EQUAL_UINT16(150,Rw_BoundedLogWaitMs(500,150));
    TEST_ASSERT_EQUAL_UINT16(0,Rw_BoundedLogWaitMs(25,0));
}
static void test_spi_divisor_from_independent_stm32_br_table(void)
{
    /* RM0090 CR1.BR mapping: 000..111 select /2,/4,/8,/16,/32,/64,/128,/256. */
    TEST_ASSERT_EQUAL_UINT16(64,Rw_SpiDivisorFromBr(5));
    TEST_ASSERT_EQUAL_UINT16(128,Rw_SpiDivisorFromBr(6));
    TEST_ASSERT_EQUAL_UINT16(0,Rw_SpiDivisorFromBr(8));
    TEST_ASSERT_EQUAL_UINT32(656250,42000000UL/Rw_SpiDivisorFromBr(5));
    TEST_ASSERT_EQUAL_UINT32(328125,42000000UL/Rw_SpiDivisorFromBr(6));
}
static void test_bus_busy_cleanup(void)
{
    for (unsigned i=1;i<=2;++i) {
        Fake f={0};uint16_t n=999;f.fail_begin=i;
        TEST_ASSERT_EQUAL(RW_BUS_BUSY,run(&f,&n));
        TEST_ASSERT_EQUAL_UINT(i-1,f.ends);TEST_ASSERT_FALSE(f.selected);
        TEST_ASSERT_EQUAL_UINT(0,n);
    }
}
static void test_transfer_errors_release_bus(void)
{
    for (unsigned i=1;i<=3;++i) {
        Fake f={0};uint16_t n=999;f.fail_transfer=i;
        TEST_ASSERT_EQUAL(i < 3U ? RW_OK : RW_IO_ERROR,run(&f,&n));
        TEST_ASSERT_EQUAL_UINT(f.begins,f.ends);TEST_ASSERT_FALSE(f.selected);
        if (i == 3U) TEST_ASSERT_EQUAL_UINT(0,n);
    }
}
static void test_timeout_at_each_irq_wait(void)
{
    for (unsigned i=1;i<=2;++i) {
        Fake f={0};uint16_t n=999;f.fail_wait=i;
        TEST_ASSERT_EQUAL(i == 1U ? RW_OK : RW_TIMEOUT,run(&f,&n));
        TEST_ASSERT_EQUAL_UINT(f.begins,f.ends);TEST_ASSERT_FALSE(f.selected);
        if (i == 1U) {
            TEST_ASSERT_EQUAL_UINT(3,f.waits);
            TEST_ASSERT_EQUAL_UINT(2,f.p1_count);
        } else {
            TEST_ASSERT_EQUAL_UINT(2,f.waits);
            TEST_ASSERT_EQUAL_UINT(1,f.p1_count);
            TEST_ASSERT_EQUAL_UINT(0,n);
        }
    }
}
static void test_stale_sequence_and_backpressure_cleanup(void)
{
    Fake f={0};uint16_t n;f.bad_p4_sequence_count=RW_MAX_ATTEMPTS;
    TEST_ASSERT_EQUAL(RW_BAD_SEQUENCE,run(&f,&n));
    TEST_ASSERT_EQUAL_UINT(6,f.ends);TEST_ASSERT_FALSE(f.selected);
    memset(&f,0,sizeof(f));f.not_ready=1;
    TEST_ASSERT_EQUAL(RW_NOT_READY,run(&f,&n));
    TEST_ASSERT_EQUAL_UINT(6,f.ends);TEST_ASSERT_EQUAL_UINT(6,f.transfers);
    TEST_ASSERT_FALSE(f.selected);
}
static void test_malformed_header_releases_bus(void)
{
    for (unsigned i=1;i<=2;++i) {
        Fake f={0};uint16_t n=999;
        if(i==1) f.invalid_p3_count=RW_MAX_ATTEMPTS;
        else f.invalid_p4_magic_count=RW_MAX_ATTEMPTS;
        TEST_ASSERT_EQUAL(RW_BAD_HEADER,run(&f,&n));
        TEST_ASSERT_EQUAL_UINT(i==1 ? 3U : 6U,f.ends);TEST_ASSERT_FALSE(f.selected);
        TEST_ASSERT_EQUAL_UINT(0,n);
    }
}
static void test_init_empty_response_packet(void)
{
    const uint8_t init[] = {12,0,0,0,5,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
    size_t count=999;
    TEST_ASSERT_EQUAL(RW_OK,Rw_Response(init,sizeof(init),0,NULL,0,&count));
    TEST_ASSERT_EQUAL_UINT(0,count);
    Fake f={0};RwIo io=make_io(&f);
    RwTransport state={0};uint16_t n;
    memset(tx,0,sizeof(tx));
    TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,0,rx,sizeof(rx),&n));
    TEST_ASSERT_EQUAL_UINT(24,f.payload_size);TEST_ASSERT_EQUAL_UINT(23,n);
    TEST_ASSERT_EQUAL_UINT(2,f.ends);TEST_ASSERT_FALSE(f.selected);
}
int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_header_and_command_golden_bytes);
    RUN_TEST(test_station_mode_and_scan_wire_packets);
    RUN_TEST(test_join_wpa2_packet_matches_fixed_92_byte_abi_fixture);
    RUN_TEST(test_join_limits_authentication_and_no_partial_output);
    RUN_TEST(test_join_31_byte_password_is_terminated_in_fixed_field);
    RUN_TEST(test_callbacks_validate_station_events_and_unknown_ids);
    RUN_TEST(test_scan_callback_parses_only_bounded_non_sensitive_fields);
    RUN_TEST(test_hardware_scan_header_fields_and_sequence_rule);
    RUN_TEST(test_scan_callback_80_byte_fixture_metadata);
    RUN_TEST(test_structurally_valid_144_byte_scan_record_uses_fixed_info_prefix);
    RUN_TEST(test_malformed_callback_lengths_and_ssid_are_rejected);
    RUN_TEST(test_scan_summary_caps_ap_count_and_marks_completion);
    RUN_TEST(test_multiple_queued_callbacks_and_bounded_drain_budget);
    RUN_TEST(test_unknown_packet_type_is_reported_without_callback_reads);
    RUN_TEST(test_header_validation);
    RUN_TEST(test_phase_one_sequence_and_wrap);
    RUN_TEST(test_response_validation);
    RUN_TEST(test_response_52_byte_get_sn_accepts_exact_capacity_binary);
    RUN_TEST(test_response_52_byte_get_sn_rejects_31_byte_capacity);
    RUN_TEST(test_get_sn_value_above_command_maximum_is_rejected);
    RUN_TEST(test_get_vsr_24_byte_value_accepts_exact_capacity);
    RUN_TEST(test_get_vsr_23_byte_destination_rejects_without_partial_copy);
    RUN_TEST(test_get_vsr_25_byte_value_rejects_command_maximum);
    RUN_TEST(test_get_vsr_binary_value_is_length_delimited_and_text_rejected);
    RUN_TEST(test_get_vsr_outer_and_nested_length_mismatch_copy_nothing);
    RUN_TEST(test_version_text_checks_complete_length_and_optional_terminator);
    RUN_TEST(test_response_diagnostic_outer_length_failures);
    RUN_TEST(test_response_diagnostic_nested_and_minimum_lengths);
    RUN_TEST(test_response_diagnostic_valid_and_exact_capacity);
    RUN_TEST(test_response_diagnostic_unavailable_fields_and_zero_values);
    RUN_TEST(test_response_diagnostic_packet_bounds);
    RUN_TEST(test_response_diagnostic_null_arguments_are_safe);
    RUN_TEST(test_two_phase_transaction_alignment);
    RUN_TEST(test_transport_padded_lengths_51_52_53);
    RUN_TEST(test_same_sequence_reused_after_phase4_sequence_mismatch);
    RUN_TEST(test_invalid_phase3_never_sends_phase2_and_stops_after_three);
    RUN_TEST(test_delayed_valid_phase3_retries_same_sequence);
    RUN_TEST(test_phase3_irq_timeout_retries_same_sequence);
    RUN_TEST(test_phase4_capacity_and_padded_length_protection);
    RUN_TEST(test_transport_trace_overflow_is_explicit);
    RUN_TEST(test_bus_busy_cleanup);
    RUN_TEST(test_transfer_errors_release_bus);
    RUN_TEST(test_timeout_at_each_irq_wait);
    RUN_TEST(test_stale_sequence_and_backpressure_cleanup);
    RUN_TEST(test_malformed_header_releases_bus);
    RUN_TEST(test_init_empty_response_packet);
    RUN_TEST(test_response_length_capacity_boundaries);
    RUN_TEST(test_header_diagnostic_classification);
    RUN_TEST(test_full_phase3_header_inspection);
    RUN_TEST(test_full_phase4_header_and_sequence_validation);
    RUN_TEST(test_header_inspection_rejects_bad_magic_and_length);
    RUN_TEST(test_all_zero_header_inspection);
    RUN_TEST(test_complete_header_diagnostic_format);
    RUN_TEST(test_diagnostic_log_wait_is_bounded);
    RUN_TEST(test_spi_divisor_from_independent_stm32_br_table);
    RUN_TEST(test_malformed_callback_is_parsed_after_transport_cleanup);
    return UNITY_END();
}
