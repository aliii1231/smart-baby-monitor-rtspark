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
    [66]=0x02, [67]=0x11, [68]=0x22, [69]=0x33, [70]=0x44, [71]=0x55,
    [76]='1', [77]='2', [78]='3', [79]='4',
    [80]='5', [81]='6', [82]='7', [83]='8'
};
static const uint8_t test_bssid[6] = {0x02,0x11,0x22,0x33,0x44,0x55};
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
    [70]=0x02, [71]=0x11, [72]=0x22, [73]=0x33, [74]=0x44, [75]=0x55,
    [36]=4, [37]='T', [38]='E', [39]='S', [40]='T'
};
/* Python fixture: pack('<IIIII',136,6,9,124,0) + the 60-byte
 * rt_wlan_info prefix used above + bytes(64). The 144-byte transport packet
 * is structurally consistent; trailing scan bytes are deliberately opaque. */
static const uint8_t callback_scan_extended_144[144] = {
    [0]=136, [4]=6, [8]=9, [12]=124,
    [20]=4, [22]=64, [24]=1, [32]=6, [34]=0xD6, [35]=0xFF,
    [70]=0x02, [71]=0x11, [72]=0x22, [73]=0x33, [74]=0x44, [75]=0x55,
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
                      test_bssid,RW_WIFI_SECURITY_WPA2_AES_PSK,6U,password,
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
    static const uint8_t zero_bssid[6]={0};
    static const uint8_t multicast_bssid[6]={0x01,0x11,0x22,0x33,0x44,0x55};
    static const uint8_t broadcast_bssid[6]={0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    uint8_t canary[RW_PACKET_SIZE];
    size_t length=999U;
    memset(canary,0xA5,sizeof(canary));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),test_bssid,6U,6U,
                      valid_password,sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),
                      test_bssid,RW_WIFI_SECURITY_OPEN,6U,valid_password,
                      sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),
                      test_bssid,RW_WIFI_SECURITY_WPA2_AES_PSK,6U,valid_password,7U,
                      &length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),
                      test_bssid,RW_WIFI_SECURITY_WPA2_AES_PSK,6U,long_password,
                      sizeof(long_password),&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,0U,test_bssid,RW_WIFI_SECURITY_OPEN,6U,
                      NULL,0U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),zero_bssid,
                      RW_WIFI_SECURITY_WPA2_AES_PSK,6U,valid_password,
                      sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),multicast_bssid,
                      RW_WIFI_SECURITY_WPA2_AES_PSK,6U,valid_password,
                      sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),broadcast_bssid,
                      RW_WIFI_SECURITY_WPA2_AES_PSK,6U,valid_password,
                      sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),test_bssid,
                      RW_WIFI_SECURITY_WPA2_AES_PSK,0U,valid_password,
                      sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,
        Rw_EncodeJoin(tx,sizeof(tx),ssid,sizeof(ssid),test_bssid,
                      RW_WIFI_SECURITY_WPA2_AES_PSK,15U,valid_password,
                      sizeof(valid_password)-1U,&length));
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_EncodeJoin(canary,107U,ssid,sizeof(ssid),test_bssid,
                      RW_WIFI_SECURITY_WPA2_AES_PSK,6U,valid_password,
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
                      test_bssid,RW_WIFI_SECURITY_WPA2_AES_PSK,6U,password,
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
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_WifiApplyCallback(&state,&callback));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_STATION,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_ASSOCIATING,state);
    TEST_ASSERT_EQUAL_STRING("ASSOCIATING",Rw_WifiStateName(state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiApplyCallback(&state,&callback));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
    TEST_ASSERT_EQUAL_STRING("ASSOCIATED",Rw_WifiStateName(state));

    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_connect_failed,
                      sizeof(callback_connect_failed),&callback));
    TEST_ASSERT_EQUAL_UINT(7,callback.remote_result);
    state=RW_WIFI_STATE_STATION;
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiApplyCallback(&state,&callback));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_FAULT,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_disconnected,
                      sizeof(callback_disconnected),&callback));
    state=RW_WIFI_STATE_CONNECTED;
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
static void test_join_ack_without_connect_stays_unassociated(void)
{
    RwWifiState state=RW_WIFI_STATE_STATION;
    char line[64];
    /* The successful JOIN response is only an acknowledgement; this state
     * transition is deliberately distinct from receiving CONNECT. */
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_ASSOCIATING,state);
    TEST_ASSERT_NOT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_FormatJoinStatus(line,sizeof(line),state,RW_OK));
    TEST_ASSERT_EQUAL_STRING("RW007 JOIN state=ASSOCIATING status=OK",line);
    Rw_WifiAssociationTimeout(&state);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_FAULT,state);
    TEST_ASSERT_NOT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
}
static void test_connect_requires_zero_result_and_empty_value(void)
{
    uint8_t callback_packet[sizeof(callback_connected)];
    RwCallback callback;
    RwWifiState state=RW_WIFI_STATE_ASSOCIATING;
    memcpy(callback_packet,callback_connected,sizeof(callback_packet));
    callback_packet[16]=1U; /* remote result != success */
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_packet,
                      sizeof(callback_packet),&callback));
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_WifiApplyCallback(&state,&callback));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_ASSOCIATING,state);

    const uint8_t unexpected_value[21] = {
        13,0,0,0, 6,0,0,0, 1,0,0,0, 1,0,0,0, 0,0,0,0, 0xAA
    };
    RwPacketDiagnostics diag;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ParseCallbackEx(unexpected_value,sizeof(unexpected_value),
                           &callback,&diag));
    TEST_ASSERT_EQUAL(RW_DIAG_CALLBACK_VALUE_LENGTH,diag.reason);
}
static void test_disconnect_callback_retains_numeric_result_without_reason_semantics(void)
{
    uint8_t packet[sizeof(callback_disconnected)];
    RwCallback callback;
    RwJoinAttempt attempt={0};
    RwCallbackDecision decision=RW_CALLBACK_DECISION_IGNORED;
    RwWifiState state=RW_WIFI_STATE_ASSOCIATING;
    memcpy(packet,callback_disconnected,sizeof(packet));
    /* Callback result is the independently defined field at byte offset 16. */
    packet[16]=0x2AU;

    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(packet,sizeof(packet),&callback));
    TEST_ASSERT_EQUAL_UINT(RW_WLAN_EVENT_DISCONNECT,callback.event_id);
    TEST_ASSERT_EQUAL_UINT(0U,callback.value_length);
    TEST_ASSERT_EQUAL_UINT(42U,callback.remote_result);
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,1U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&callback,
                                                100U,&decision));
    /* Deliberately changed from the old ASSOCIATING -> DISCONNECTED rule:
     * before any CONNECT, this event is provisional and keeps the wait open. */
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_PROVISIONAL,decision);
    TEST_ASSERT_EQUAL_UINT(1U,attempt.provisional_disconnects);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_ASSOCIATING,state);
}

static void test_join_attempt_disconnect_then_connect_reaches_connected(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback disconnect={.kind=RW_CALLBACK_DISCONNECTED};
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,1U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,100U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&disconnect,
                                                1200U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_PROVISIONAL,decision);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_ASSOCIATING,state);
    connect.remote_result=0U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                1300U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_ACCEPTED,decision);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
    TEST_ASSERT_EQUAL_UINT(1U,attempt.provisional_disconnects);
}

static void test_join_attempt_connect_only_reaches_connected(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED,.remote_result=0U};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,2U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,500U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                501U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_ACCEPTED,decision);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
    TEST_ASSERT_EQUAL_UINT(0U,attempt.provisional_disconnects);
}

static void test_join_attempt_provisional_disconnect_does_not_extend_deadline(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback disconnect={.kind=RW_CALLBACK_DISCONNECTED};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,3U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,100U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&disconnect,
                                                15000U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_PROVISIONAL,decision);
    TEST_ASSERT_EQUAL_UINT(1U,attempt.provisional_disconnects);
    TEST_ASSERT_EQUAL_UINT(14900U,attempt.first_disconnect_after_ack_ms);
    TEST_ASSERT_EQUAL_UINT(100U,attempt.start_tick);
    TEST_ASSERT_FALSE(Rw_JoinAttemptExpired(&attempt,15099U));
    TEST_ASSERT_TRUE(Rw_JoinAttemptExpired(&attempt,15100U));
    Rw_WifiAssociationTimeout(&state);
    Rw_JoinAttemptClose(&attempt);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_FAULT,state);
    TEST_ASSERT_FALSE(attempt.open);
}

static void test_join_attempt_connect_then_disconnect_is_real_link_loss(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED,.remote_result=0U};
    RwCallback disconnect={.kind=RW_CALLBACK_DISCONNECTED};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,4U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,100U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                200U,&decision));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&disconnect,
                                                300U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_ACCEPTED,decision);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_DISCONNECTED,state);
    TEST_ASSERT_TRUE(attempt.connected);
}

static void test_join_attempt_connect_fail_after_provisional_disconnect_faults(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback disconnect={.kind=RW_CALLBACK_DISCONNECTED};
    RwCallback failed={.kind=RW_CALLBACK_CONNECT_FAILED,.remote_result=7U};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,5U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,100U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&disconnect,
                                                200U,&decision));
    TEST_ASSERT_EQUAL(RW_REMOTE_ERROR,Rw_JoinAttemptApply(&attempt,&state,
        &failed,300U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_ACCEPTED,decision);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_FAULT,state);
}

static void test_join_attempt_connect_before_ack_survives_successful_ack(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED,.remote_result=0U};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,6U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                150U,&decision));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,200U));
    TEST_ASSERT_EQUAL_UINT(200U,attempt.start_tick);
    TEST_ASSERT_FALSE(Rw_JoinAttemptExpired(&attempt,20000U));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
}

static void test_join_attempt_connect_before_failed_ack_forces_fault_and_closes(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED,.remote_result=0U};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,7U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                150U,&decision));
    TEST_ASSERT_EQUAL(RW_TIMEOUT,Rw_JoinAttemptAck(&attempt,&state,
                                                  RW_TIMEOUT,200U));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_FAULT,state);
    TEST_ASSERT_FALSE(attempt.open);
}

static void test_join_attempt_pre_ack_disconnect_ack_then_connect(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback disconnect={.kind=RW_CALLBACK_DISCONNECTED};
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED,.remote_result=0U};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,8U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&disconnect,
                                                150U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_PROVISIONAL,decision);
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,200U));
    TEST_ASSERT_EQUAL_UINT(200U,attempt.start_tick);
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                250U,&decision));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
    TEST_ASSERT_EQUAL_UINT(1U,attempt.provisional_disconnects);
    TEST_ASSERT_FALSE(attempt.has_disconnect_after_ack);
}

static void test_join_attempt_connect_without_attempt_or_after_timeout_is_stale(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED,.remote_result=0U};
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                100U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_IGNORED,decision);
    TEST_ASSERT_EQUAL_UINT(1U,attempt.stale_events);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_STATION,state);

    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,9U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,1000U));
    TEST_ASSERT_TRUE(Rw_JoinAttemptExpired(&attempt,16000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                16000U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_IGNORED,decision);
    TEST_ASSERT_EQUAL_UINT(2U,attempt.stale_events);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_ASSOCIATING,state);
    Rw_WifiAssociationTimeout(&state);
    Rw_JoinAttemptClose(&attempt);
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                16001U,&decision));
    TEST_ASSERT_EQUAL_UINT(3U,attempt.stale_events);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_FAULT,state);
}

static void test_join_attempt_nonzero_connect_result_is_failure(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED,.remote_result=1U};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,10U,15000U));
    TEST_ASSERT_EQUAL(RW_REMOTE_ERROR,Rw_JoinAttemptApply(&attempt,&state,
        &connect,100U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_REJECTED,decision);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_FAULT,state);
    TEST_ASSERT_FALSE(attempt.connected);
}

static void test_join_attempt_duplicate_connect_is_ignored_and_counted(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED,.remote_result=0U};
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,11U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                100U,&decision));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                101U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_IGNORED,decision);
    TEST_ASSERT_EQUAL_UINT(1U,attempt.stale_events);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
}

static void test_join_attempt_deadline_is_wrap_safe(void)
{
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    const uint32_t start=0xFFFFFF00UL;
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,12U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,start));
    TEST_ASSERT_FALSE(Rw_JoinAttemptExpired(&attempt,start+14999UL));
    TEST_ASSERT_TRUE(Rw_JoinAttemptExpired(&attempt,start+15000UL));
    TEST_ASSERT_EQUAL(start,attempt.start_tick);
}

static void test_join_attempt_claim_is_one_shot(void)
{
    uint8_t attempted=0U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ClaimJoinAttempt(&attempted,
                                               RW_WIFI_STATE_STATION));
    TEST_ASSERT_EQUAL_UINT(1U,attempted);
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_ClaimJoinAttempt(&attempted,
                                               RW_WIFI_STATE_STATION));
    attempted=0U; /* The owner resets this only after closing the old attempt. */
    TEST_ASSERT_EQUAL(RW_OK,Rw_ClaimJoinAttempt(&attempted,
                                               RW_WIFI_STATE_DISCONNECTED));
    TEST_ASSERT_EQUAL_UINT(1U,attempted);
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_ClaimJoinAttempt(&attempted,
                                               RW_WIFI_STATE_DISCONNECTED));
}

static void test_reconnect_policy_backoff_is_bounded_and_wrap_safe(void)
{
    static const uint32_t expected[] = {
        1000U, 2000U, 4000U, 8000U, 16000U, 30000U, 30000U
    };
    RwReconnectPolicy policy={0};
    uint32_t now=100U;
    for (size_t i=0U; i<sizeof(expected)/sizeof(expected[0]); ++i) {
        uint32_t delay=Rw_ReconnectPolicySchedule(&policy,now);
        TEST_ASSERT_EQUAL_UINT32(expected[i],delay);
        TEST_ASSERT_EQUAL_UINT32(delay,
            Rw_ReconnectPolicySchedule(&policy,now));
        TEST_ASSERT_EQUAL_UINT8(0U,
            Rw_ReconnectPolicyTakeDue(&policy,now+delay-1U));
        TEST_ASSERT_EQUAL_UINT8(1U,
            Rw_ReconnectPolicyTakeDue(&policy,now+delay));
        now+=delay;
    }
    Rw_ReconnectPolicyReset(&policy);
    TEST_ASSERT_EQUAL_UINT32(1000U,
        Rw_ReconnectPolicySchedule(&policy,UINT32_MAX-500U));
    TEST_ASSERT_EQUAL_UINT8(0U,
        Rw_ReconnectPolicyTakeDue(&policy,498U));
    TEST_ASSERT_EQUAL_UINT8(1U,
        Rw_ReconnectPolicyTakeDue(&policy,499U));
}

static void test_disconnect_closes_old_attempt_and_second_join_recovers(void)
{
    RwReconnectPolicy policy={0};
    RwJoinAttempt attempt={0};
    RwWifiState state=RW_WIFI_STATE_STATION;
    RwCallbackDecision decision;
    RwCallback connect={.kind=RW_CALLBACK_CONNECTED,.remote_result=0U};
    RwCallback disconnect={.kind=RW_CALLBACK_DISCONNECTED};
    uint8_t attempted=0U;

    TEST_ASSERT_EQUAL(RW_OK,Rw_ClaimJoinAttempt(&attempted,state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,1U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,100U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                200U,&decision));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&disconnect,
                                                300U,&decision));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_DISCONNECTED,state);
    TEST_ASSERT_TRUE(attempt.connected);

    Rw_JoinAttemptClose(&attempt);
    attempted=0U;
    TEST_ASSERT_EQUAL_UINT32(1000U,
        Rw_ReconnectPolicySchedule(&policy,300U));
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_WifiApplyCallback(&state,&connect));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_DISCONNECTED,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ClaimJoinAttempt(&attempted,state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,2U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,1400U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                1500U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_ACCEPTED,decision);
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
    Rw_ReconnectPolicyReset(&policy);
    TEST_ASSERT_EQUAL_UINT8(0U,policy.armed);

    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&disconnect,
                                                1600U,&decision));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_DISCONNECTED,state);
    Rw_JoinAttemptClose(&attempt);
    attempted=0U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ClaimJoinAttempt(&attempted,state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,3U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptAck(&attempt,&state,RW_OK,1800U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&connect,
                                                1900U,&decision));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED,state);
}

static void test_callback_trace_includes_attempt_id_and_provisional_decision(void)
{
    RwJoinAttempt attempt={0};
    RwCallbackTrace trace={0};
    RwCallback callback={.kind=RW_CALLBACK_DISCONNECTED,
                         .event_id=RW_WLAN_EVENT_DISCONNECT};
    RwCallbackDecision decision;
    RwWifiState state=RW_WIFI_STATE_STATION;
    const RwCallbackTraceRecord *record=NULL;
    char line[192];
    TEST_ASSERT_EQUAL(0,RW_CALLBACK_DECISION_ACCEPTED);
    TEST_ASSERT_EQUAL(1,RW_CALLBACK_DECISION_REJECTED);
    TEST_ASSERT_EQUAL(2,RW_CALLBACK_DECISION_IGNORED);
    TEST_ASSERT_EQUAL(3,RW_CALLBACK_DECISION_PROVISIONAL);
    TEST_ASSERT_EQUAL(RW_OK,Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptBegin(&attempt,42U,15000U));
    TEST_ASSERT_EQUAL(RW_OK,Rw_JoinAttemptApply(&attempt,&state,&callback,
                                                100U,&decision));
    TEST_ASSERT_EQUAL(RW_CALLBACK_DECISION_PROVISIONAL,decision);
    TEST_ASSERT_EQUAL(RW_OK,Rw_CallbackTraceAppendForAttempt(&trace,&callback,
        RW_CALLBACK_PHASE_JOIN_SUBMISSION,state,state,RW_OK,decision,
        attempt.attempt_id,&record));
    TEST_ASSERT_EQUAL(RW_OK,Rw_FormatCallbackTrace(line,sizeof(line),record));
    TEST_ASSERT_EQUAL_STRING(
        "RW007 cb seq=1 attempt=42 phase=JOIN_SUBMIT event=3 kind=disconnected rr=0 vl=0 decision=PROVISIONAL parse=OK status=OK state=ASSOCIATING>ASSOCIATING",
        line);
}
static void test_callback_trace_records_order_context_and_privacy_safe_fields(void)
{
    RwCallbackTrace trace={0};
    RwCallback callback={0};
    const RwCallbackTraceRecord *record=NULL;
    char line[160];
    memcpy(callback.ssid,"SECRET",6U);
    memcpy(callback.bssid,test_bssid,sizeof(callback.bssid));
    callback.kind=RW_CALLBACK_CONNECTED;
    callback.event_id=RW_WLAN_EVENT_CONNECT;
    callback.remote_result=0U;

    TEST_ASSERT_EQUAL(RW_OK,Rw_CallbackTraceAppend(&trace,&callback,
        RW_CALLBACK_PHASE_JOIN_SUBMISSION,RW_WIFI_STATE_STATION,
        RW_WIFI_STATE_STATION,RW_UNEXPECTED,RW_CALLBACK_DECISION_REJECTED,
        &record));
    TEST_ASSERT_EQUAL_UINT(1U,record->sequence);
    TEST_ASSERT_EQUAL(RW_OK,Rw_FormatCallbackTrace(line,sizeof(line),record));
    TEST_ASSERT_EQUAL_STRING(
        "RW007 cb seq=1 attempt=0 phase=JOIN_SUBMIT event=1 kind=connected rr=0 vl=0 decision=REJECTED parse=OK status=UNEXPECTED state=STATION>STATION",
        line);
    TEST_ASSERT_NULL(strstr(line,"SECRET"));
    TEST_ASSERT_NULL(strstr(line,"02:11:22:33:44:55"));

    callback.kind=RW_CALLBACK_DISCONNECTED;
    callback.event_id=RW_WLAN_EVENT_DISCONNECT;
    callback.value_length=0U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_CallbackTraceAppend(&trace,&callback,
        RW_CALLBACK_PHASE_ASSOCIATION_WAIT,RW_WIFI_STATE_ASSOCIATING,
        RW_WIFI_STATE_ASSOCIATING,RW_OK,RW_CALLBACK_DECISION_PROVISIONAL,
        &record));
    TEST_ASSERT_EQUAL_UINT(2U,record->sequence);
    TEST_ASSERT_EQUAL(RW_OK,Rw_FormatCallbackTrace(line,sizeof(line),record));
    TEST_ASSERT_EQUAL_STRING(
        "RW007 cb seq=2 attempt=0 phase=JOIN_WAIT event=3 kind=disconnected rr=0 vl=0 decision=PROVISIONAL parse=OK status=OK state=ASSOCIATING>ASSOCIATING",
        line);
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_FormatCallbackTrace(line,8U,record));
    TEST_ASSERT_EQUAL_STRING("",line);
}
static void test_post_disconnect_delayed_connect_is_traced_without_state_change(void)
{
    RwPostDisconnectObservation observation;
    RwCallbackTrace trace={0};
    RwCallback callback;
    RwWifiState state=RW_WIFI_STATE_DISCONNECTED;
    const RwCallbackTraceRecord *record=NULL;
    char line[192];

    Rw_PostDisconnectObservationBegin(&observation,100U);
    TEST_ASSERT_TRUE(Rw_PostDisconnectObservationActive(&observation,350U));
    TEST_ASSERT_TRUE(Rw_PostDisconnectObservationRecordExchange(&observation));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_connected,
                                             sizeof(callback_connected),
                                             &callback));
    Rw_PostDisconnectObservationRecordCallback(&observation);
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_WifiApplyCallback(&state,&callback));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_DISCONNECTED,state);
    TEST_ASSERT_EQUAL(RW_OK,Rw_CallbackTraceAppend(&trace,&callback,
        RW_CALLBACK_PHASE_POST_DISCONNECT,state,state,RW_UNEXPECTED,
        RW_CALLBACK_DECISION_REJECTED,&record));
    TEST_ASSERT_EQUAL(RW_OK,Rw_FormatCallbackTrace(line,sizeof(line),record));
    TEST_ASSERT_EQUAL_STRING(
        "RW007 cb seq=1 attempt=0 phase=POST_DISCONNECT event=1 kind=connected rr=0 vl=0 decision=REJECTED parse=OK status=UNEXPECTED state=DISCONNECTED>DISCONNECTED",
        line);
    TEST_ASSERT_EQUAL_UINT(1U,observation.callbacks);
    TEST_ASSERT_EQUAL_STRING("CALLBACKS_OBSERVED",
        Rw_PostDisconnectObservationStatus(&observation));
}
static void test_post_disconnect_no_callbacks_has_explicit_status(void)
{
    RwPostDisconnectObservation observation;
    Rw_PostDisconnectObservationBegin(&observation,500U);
    TEST_ASSERT_EQUAL_STRING("NO_ADDITIONAL_CALLBACKS",
        Rw_PostDisconnectObservationStatus(&observation));
    TEST_ASSERT_EQUAL_UINT(0U,observation.callbacks);
    TEST_ASSERT_EQUAL_UINT(0U,observation.malformed_packets);
}
static void test_post_disconnect_malformed_packet_is_counted_not_a_callback(void)
{
    uint8_t malformed[sizeof(callback_connected)];
    RwCallback callback;
    RwPacketDiagnostics diagnostics;
    RwPostDisconnectObservation observation;
    memcpy(malformed,callback_connected,sizeof(malformed));
    malformed[12]=1U; /* Declares one value byte, but no value byte is present. */
    Rw_PostDisconnectObservationBegin(&observation,0U);
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_ParseCallbackEx(malformed,
        sizeof(malformed),&callback,&diagnostics));
    Rw_PostDisconnectObservationRecordMalformed(&observation);
    TEST_ASSERT_EQUAL_UINT(0U,observation.callbacks);
    TEST_ASSERT_EQUAL_UINT(1U,observation.malformed_packets);
    TEST_ASSERT_EQUAL_STRING("NO_ADDITIONAL_CALLBACKS",
        Rw_PostDisconnectObservationStatus(&observation));
}
static void test_post_disconnect_window_handles_wrap_and_poll_ceiling(void)
{
    RwPostDisconnectObservation observation;
    uint32_t start=UINT32_MAX-2000U;
    Rw_PostDisconnectObservationBegin(&observation,start);
    TEST_ASSERT_TRUE(Rw_PostDisconnectObservationActive(&observation,
                                                         start+4999U));
    TEST_ASSERT_FALSE(Rw_PostDisconnectObservationActive(&observation,
                                                          start+5000U));

    Rw_PostDisconnectObservationBegin(&observation,100U);
    for (uint8_t i=0U;i<RW007_POST_DISCONNECT_MAX_EXCHANGES;++i)
        TEST_ASSERT_TRUE(Rw_PostDisconnectObservationRecordExchange(
            &observation));
    TEST_ASSERT_FALSE(Rw_PostDisconnectObservationActive(&observation,101U));
    TEST_ASSERT_FALSE(Rw_PostDisconnectObservationRecordExchange(
        &observation));
}
static void test_post_disconnect_observation_does_not_rearm_join(void)
{
    uint8_t attempted=0U;
    RwPostDisconnectObservation observation;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ClaimJoinAttempt(&attempted,
                                               RW_WIFI_STATE_STATION));
    TEST_ASSERT_EQUAL_UINT(1U,attempted);
    Rw_PostDisconnectObservationBegin(&observation,0U);
    Rw_PostDisconnectObservationRecordCallback(&observation);
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_ClaimJoinAttempt(&attempted,
                                               RW_WIFI_STATE_DISCONNECTED));
    TEST_ASSERT_EQUAL_UINT(1U,attempted);
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_ClaimJoinAttempt(&attempted,
                                               RW_WIFI_STATE_STATION));
    TEST_ASSERT_EQUAL_UINT(1U,attempted);
}
static void test_callback_trace_is_bounded_and_reports_overflow(void)
{
    RwCallbackTrace trace={0};
    RwCallback callback={0};
    const RwCallbackTraceRecord *record=NULL;
    callback.kind=RW_CALLBACK_UNKNOWN;
    for (uint32_t i=0U;i<RW_CALLBACK_TRACE_CAPACITY;++i) {
        callback.event_id=100U+i;
        TEST_ASSERT_EQUAL(RW_OK,Rw_CallbackTraceAppend(&trace,&callback,
            RW_CALLBACK_PHASE_OTHER,RW_WIFI_STATE_STATION,
            RW_WIFI_STATE_STATION,RW_UNEXPECTED,RW_CALLBACK_DECISION_IGNORED,
            &record));
        TEST_ASSERT_EQUAL_UINT(i+1U,record->sequence);
    }
    TEST_ASSERT_EQUAL(RW_RX_TOO_SMALL,Rw_CallbackTraceAppend(&trace,&callback,
        RW_CALLBACK_PHASE_OTHER,RW_WIFI_STATE_STATION,
        RW_WIFI_STATE_STATION,RW_UNEXPECTED,RW_CALLBACK_DECISION_IGNORED,
        &record));
    TEST_ASSERT_NULL(record);
    TEST_ASSERT_EQUAL_UINT(RW_CALLBACK_TRACE_CAPACITY,trace.count);
    TEST_ASSERT_EQUAL_UINT(RW_CALLBACK_TRACE_CAPACITY+1U,trace.next_sequence);
    TEST_ASSERT_EQUAL_UINT(1U,trace.overflow);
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
static void test_scan_band_values_decode_little_endian_from_rt_wlan_info(void)
{
    /* Literal bytes/expectations from RT-Thread v4.0.3 wlan_dev.h:
     * 5 GHz=0, 2.4 GHz=1, UNKNOWN=0x7fffffff. The band field is at
     * rt_wlan_info offset 4, hence packet offset 24 after the 20-byte envelope. */
    static const struct {
        uint8_t bytes[4];
        uint32_t expected;
    } vectors[] = {
        {{0x00,0x00,0x00,0x00}, 0x00000000UL},
        {{0x01,0x00,0x00,0x00}, 0x00000001UL},
        {{0xFF,0xFF,0xFF,0x7F}, 0x7FFFFFFFUL}
    };
    uint8_t packet[sizeof(callback_scan_ap)];
    RwCallback callback;
    for (size_t i = 0U; i < sizeof(vectors)/sizeof(vectors[0]); ++i) {
        memcpy(packet, callback_scan_ap, sizeof(packet));
        memcpy(packet + 24U, vectors[i].bytes, sizeof(vectors[i].bytes));
        TEST_ASSERT_EQUAL(RW_OK,
            Rw_ParseCallback(packet, sizeof(packet), &callback));
        TEST_ASSERT_EQUAL_UINT32(vectors[i].expected, callback.band);
        TEST_ASSERT_EQUAL_UINT32(0x00400004UL, callback.security);
        TEST_ASSERT_EQUAL_INT16(6, callback.channel);
    }
}
static void test_selection_does_not_gate_on_scan_band(void)
{
    static const uint8_t target[]={'T','E','S','T'};
    static const struct {
        uint8_t bytes[4];
        RwApSelectionStatus expected;
    } vectors[] = {
        {{0x00,0x00,0x00,0x00}, RW_AP_SELECT_OK},
        {{0x01,0x00,0x00,0x00}, RW_AP_SELECT_OK},
        {{0xFF,0xFF,0xFF,0x7F}, RW_AP_SELECT_OK},
        {{0xFC,0xC9,0xBE,0xFF}, RW_AP_SELECT_OK}
    };
    uint8_t packet[sizeof(callback_scan_ap)];
    RwCallback callback;
    RwScanSummary summary;
    RwAccessPoint selected;
    for (size_t i = 0U; i < sizeof(vectors)/sizeof(vectors[0]); ++i) {
        memcpy(packet, callback_scan_ap, sizeof(packet));
        memcpy(packet + 24U, vectors[i].bytes, sizeof(vectors[i].bytes));
        TEST_ASSERT_EQUAL(RW_OK,
            Rw_ParseCallback(packet, sizeof(packet), &callback));
        Rw_ScanSummaryReset(&summary);
        TEST_ASSERT_EQUAL(RW_OK, Rw_ScanSummaryRecord(&summary, &callback));
        summary.complete = 1U;
        TEST_ASSERT_EQUAL(vectors[i].expected,
            Rw_SelectAccessPoint(&summary, target, sizeof(target), &selected));
        TEST_ASSERT_EQUAL_UINT32(
            (uint32_t)vectors[i].bytes[0] |
            ((uint32_t)vectors[i].bytes[1] << 8) |
            ((uint32_t)vectors[i].bytes[2] << 16) |
            ((uint32_t)vectors[i].bytes[3] << 24), selected.band);
    }
}
static void test_unexpected_band_diagnostic_matches_scan_record_offsets(void)
{
    /* Independent fixture laid out from v4.0.3 rt_wlan_info offsets plus the
     * 20-byte callback envelope. The suspect value is bytes FC C9 BE FF at
     * absolute packet offset 24; neighboring fields have distinct sentinels. */
    static const uint8_t target[]={'T','E','S','T'};
    uint8_t packet[sizeof(callback_scan_ap)];
    memcpy(packet, callback_scan_ap, sizeof(packet));
    packet[24]=0xFC; packet[25]=0xC9; packet[26]=0xBE; packet[27]=0xFF;
    packet[28]=0x78; packet[29]=0x56; packet[30]=0x34; packet[31]=0x12;
    packet[32]=11; packet[33]=0;
    packet[34]=0xD6; packet[35]=0xFF; /* signed RSSI = -42 */

    RwCallback callback;
    RwScanSummary summary;
    RwAccessPoint selected;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ParseCallback(packet,sizeof(packet),&callback));
    TEST_ASSERT_EQUAL_UINT32(0x00400004UL,callback.security);
    TEST_ASSERT_EQUAL_UINT32(0xFFBEC9FCUL,callback.band);
    TEST_ASSERT_EQUAL_UINT32(0x12345678UL,callback.datarate);
    TEST_ASSERT_EQUAL_INT16(11,callback.channel);
    TEST_ASSERT_EQUAL_INT16(-42,callback.rssi);

    Rw_ScanSummaryReset(&summary);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL_UINT32(0xFFBEC9FCUL,summary.aps[0].band);
    TEST_ASSERT_EQUAL_UINT32(0x12345678UL,summary.aps[0].datarate);
    TEST_ASSERT_EQUAL_INT16(11,summary.aps[0].channel);
    TEST_ASSERT_EQUAL_INT16(-42,summary.aps[0].rssi);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,
                      &(RwCallback){.kind=RW_CALLBACK_SCAN_DONE}));
    TEST_ASSERT_EQUAL(RW_AP_SELECT_OK,
        Rw_SelectAccessPoint(&summary,target,sizeof(target),&selected));
    TEST_ASSERT_EQUAL_UINT32(0xFFBEC9FCUL,selected.band);

    static const uint8_t password[]="12345678";
    size_t packet_length=0U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_EncodeJoin(tx,sizeof(tx),selected.ssid,
        selected.ssid_length,selected.bssid,selected.security,
        (uint8_t)selected.channel,password,sizeof(password)-1U,&packet_length));
    TEST_ASSERT_EQUAL_UINT(108U,packet_length); /* 16-byte envelope + 92 value */
    TEST_ASSERT_EQUAL_UINT8(92U,tx[12]);
    TEST_ASSERT_EQUAL_UINT8(0U,tx[13]);
    TEST_ASSERT_EQUAL_UINT8(0U,tx[14]);
    TEST_ASSERT_EQUAL_UINT8(0U,tx[15]);
    TEST_ASSERT_EQUAL_UINT8(RW_WIFI_BAND_2_4_GHZ,tx[20]);
    TEST_ASSERT_EQUAL_UINT8(0U,tx[21]);
    TEST_ASSERT_EQUAL_UINT8(0U,tx[22]);
    TEST_ASSERT_EQUAL_UINT8(0U,tx[23]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(test_bssid,tx+66U,sizeof(test_bssid));

    char line[160];
    TEST_ASSERT_EQUAL(RW_OK,Rw_FormatApSelectionDiagnostic(
        line,sizeof(line),RW_AP_SELECT_UNSUPPORTED_BAND,1U,&summary.aps[0]));
    TEST_ASSERT_EQUAL_STRING(
        "RW007 JOIN AP sel=UNSUPPORTED_BAND n=1 sec=0x00400004 band=4290693628/0xFFBEC9FC le=FC:C9:BE:FF rate=305419896 ch=11/0x000B rssi=-42",
        line);
    TEST_ASSERT_NULL(strstr(line,"TEST"));
    TEST_ASSERT_NULL(strstr(line,"02:11:22:33:44:55"));
    TEST_ASSERT_NULL(strstr(line,"password"));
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
static void test_ap_selection_requires_exact_unique_ssid_and_copies_bssid(void)
{
    static const uint8_t target[]={'T','E','S','T'};
    static const uint8_t partial[]={'T','E','S'};
    RwCallback callback;
    RwScanSummary summary;
    RwAccessPoint selected;
    Rw_ScanSummaryReset(&summary);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_ap,
                      sizeof(callback_scan_ap),&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_done,
                      sizeof(callback_scan_done),&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL(RW_AP_SELECT_OK,
        Rw_SelectAccessPoint(&summary,target,sizeof(target),&selected));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(test_bssid,selected.bssid,sizeof(test_bssid));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(target,selected.ssid,sizeof(target));
    TEST_ASSERT_EQUAL_UINT(RW_WIFI_SECURITY_WPA2_AES_PSK,selected.security);
    TEST_ASSERT_EQUAL_UINT(RW_WIFI_BAND_2_4_GHZ,selected.band);
    TEST_ASSERT_EQUAL_INT16(6,selected.channel);

    memset(&selected,0xA5,sizeof(selected));
    TEST_ASSERT_EQUAL(RW_AP_SELECT_NOT_FOUND,
        Rw_SelectAccessPoint(&summary,partial,sizeof(partial),&selected));
    uint8_t canary[sizeof(selected)];
    memset(canary,0xA5,sizeof(canary));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(canary,&selected,sizeof(selected));
}
static void test_ap_selection_rejects_ambiguous_or_incomplete_scan(void)
{
    static const uint8_t target[]={'T','E','S','T'};
    RwCallback callback;
    RwScanSummary summary;
    RwAccessPoint selected;
    Rw_ScanSummaryReset(&summary);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_ap,
                      sizeof(callback_scan_ap),&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_done,
                      sizeof(callback_scan_done),&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL(RW_AP_SELECT_AMBIGUOUS,
        Rw_SelectAccessPoint(&summary,target,sizeof(target),&selected));

    Rw_ScanSummaryReset(&summary);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_ap,
                      sizeof(callback_scan_ap),&callback));
    for (unsigned i=0U;i<RW_WIFI_SCAN_MAX_APS+1U;++i)
        TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_done,
                      sizeof(callback_scan_done),&callback));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    TEST_ASSERT_EQUAL(RW_AP_SELECT_SCAN_INCOMPLETE,
        Rw_SelectAccessPoint(&summary,target,sizeof(target),&selected));
    summary.overflow=0U;
    summary.complete=0U;
    TEST_ASSERT_EQUAL(RW_AP_SELECT_SCAN_INCOMPLETE,
        Rw_SelectAccessPoint(&summary,target,sizeof(target),&selected));
}
static void test_ap_selection_rejects_unsupported_network_fields(void)
{
    static const uint8_t target[]={'T','E','S','T'};
    RwCallback callback;
    RwScanSummary summary;
    RwAccessPoint selected;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_ap,
                      sizeof(callback_scan_ap),&callback));

    Rw_ScanSummaryReset(&summary);
    callback.security=RW_WIFI_SECURITY_OPEN;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
    summary.complete=1U;
    TEST_ASSERT_EQUAL(RW_AP_SELECT_UNSUPPORTED_SECURITY,
        Rw_SelectAccessPoint(&summary,target,sizeof(target),&selected));

    static const int16_t invalid_channels[]={0,15,-1};
    for (size_t i=0U;i<sizeof(invalid_channels)/sizeof(invalid_channels[0]);++i) {
        Rw_ScanSummaryReset(&summary);
        TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_ap,
                          sizeof(callback_scan_ap),&callback));
        callback.channel=invalid_channels[i];
        TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
        summary.complete=1U;
        TEST_ASSERT_EQUAL(RW_AP_SELECT_INVALID_CHANNEL,
            Rw_SelectAccessPoint(&summary,target,sizeof(target),&selected));
    }

    static const uint8_t invalid_bssids[][6]={
        {0,0,0,0,0,0}, {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF},
        {0x01,0x11,0x22,0x33,0x44,0x55}
    };
    for (size_t i=0U;i<sizeof(invalid_bssids)/sizeof(invalid_bssids[0]);++i) {
        Rw_ScanSummaryReset(&summary);
        TEST_ASSERT_EQUAL(RW_OK,Rw_ParseCallback(callback_scan_ap,
                          sizeof(callback_scan_ap),&callback));
        memcpy(callback.bssid,invalid_bssids[i],sizeof(callback.bssid));
        TEST_ASSERT_EQUAL(RW_OK,Rw_ScanSummaryRecord(&summary,&callback));
        summary.complete=1U;
        TEST_ASSERT_EQUAL(RW_AP_SELECT_INVALID_BSSID,
            Rw_SelectAccessPoint(&summary,target,sizeof(target),&selected));
    }
}
static void test_station_ethernet_packet_bounds_and_safe_drop_length(void)
{
    uint8_t packet[RW_PACKET_SIZE]={0};
    size_t frame_length=999U;
    packet[0]=14U; packet[4]=RW_DATA_TYPE_STA_ETH;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseStationEthernet(packet,22U,&frame_length));
    TEST_ASSERT_EQUAL_UINT(14U,frame_length);

    packet[0]=(uint8_t)(RW_STA_ETH_MAX_FRAME_SIZE & 0xFFU);
    packet[1]=(uint8_t)(RW_STA_ETH_MAX_FRAME_SIZE >> 8);
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ParseStationEthernet(packet,sizeof(packet),&frame_length));
    TEST_ASSERT_EQUAL_UINT(RW_STA_ETH_MAX_FRAME_SIZE,frame_length);

    packet[0]=15U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ParseStationEthernet(packet,22U,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    memset(packet,0,sizeof(packet));
    packet[4]=RW_DATA_TYPE_STA_ETH;
    TEST_ASSERT_EQUAL(RW_OK,
        Rw_ParseStationEthernet(packet,8U,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    packet[0]=1U; packet[4]=RW_DATA_TYPE_RESPONSE;
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,
        Rw_ParseStationEthernet(packet,9U,&frame_length));
    packet[0]=0xF9U; packet[1]=0x05U; /* 1529 exceeds total RX capacity. */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ParseStationEthernet(packet,1537U,&frame_length));
}
static void test_station_ethernet_rx_accepts_only_consistent_padding(void)
{
    uint8_t packet[RW_PACKET_SIZE]={0};
    size_t frame_length=0U;
    packet[0]=42U; packet[4]=RW_DATA_TYPE_STA_ETH;

    /* Exact frame length and the protocol's zero-padded transfer are both
     * valid receive envelopes; the caller counts and drops the short frame. */
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseStationEthernet(packet,50U,&frame_length));
    TEST_ASSERT_EQUAL_UINT(42U,frame_length);
    TEST_ASSERT_EQUAL(RW_OK,Rw_ParseStationEthernet(packet,52U,&frame_length));
    TEST_ASSERT_EQUAL_UINT(42U,frame_length);

    packet[51]=1U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ParseStationEthernet(packet,52U,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    packet[51]=0U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_ParseStationEthernet(packet,51U,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
}
static void test_station_ethernet_encode_golden_envelope_and_padding(void)
{
    static const uint8_t frame[15]={
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E
    };
    static const uint8_t expected_envelope[8]={
        15U,0U,0U,0U, 1U,0U,0U,0U
    };
    uint8_t packet[24];
    size_t packet_length=999U;
    memset(packet,0xA5,sizeof(packet));

    TEST_ASSERT_EQUAL(RW_OK,Rw_EncodeStationEthernet(packet,sizeof(packet),
        frame,sizeof(frame),&packet_length));
    TEST_ASSERT_EQUAL_UINT(23U,packet_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_envelope,packet,
                                  sizeof(expected_envelope));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(frame,packet+RW_STA_ETH_ENVELOPE_SIZE,
                                  sizeof(frame));
    TEST_ASSERT_EQUAL_HEX8(0U,packet[23]); /* Rounded transfer tail. */
}
static void test_station_ethernet_encode_accepts_maximum_frame(void)
{
    uint8_t frame[RW_STA_ETH_MAX_FRAME_SIZE];
    uint8_t packet[RW_PACKET_SIZE];
    size_t packet_length=0U;
    memset(frame,0x3C,sizeof(frame));
    memset(packet,0xA5,sizeof(packet));

    TEST_ASSERT_EQUAL(RW_OK,Rw_EncodeStationEthernet(packet,sizeof(packet),
        frame,sizeof(frame),&packet_length));
    TEST_ASSERT_EQUAL_UINT(RW_PACKET_SIZE,packet_length);
    TEST_ASSERT_EQUAL_HEX8(0xF0,packet[0]); /* 1520, little-endian. */
    TEST_ASSERT_EQUAL_HEX8(0x05,packet[1]);
    TEST_ASSERT_EQUAL_HEX8(0U,packet[2]);
    TEST_ASSERT_EQUAL_HEX8(0U,packet[3]);
    TEST_ASSERT_EQUAL_HEX8(RW_DATA_TYPE_STA_ETH,packet[4]);
    TEST_ASSERT_EQUAL_HEX8(0x3C,packet[RW_PACKET_SIZE-1U]);
}
static void test_station_ethernet_encode_rejects_bad_lengths_and_capacity(void)
{
    uint8_t frame[RW_STA_ETH_MAX_FRAME_SIZE+1U]={0};
    uint8_t packet[RW_PACKET_SIZE];
    uint8_t before[RW_PACKET_SIZE];
    size_t packet_length=999U;
    memset(packet,0xA5,sizeof(packet));
    memcpy(before,packet,sizeof(packet));

    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_EncodeStationEthernet(packet,
        sizeof(packet),frame,RW_STA_ETH_MIN_FRAME_SIZE-1U,&packet_length));
    TEST_ASSERT_EQUAL_UINT(0U,packet_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(before,packet,sizeof(packet));

    packet_length=999U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_EncodeStationEthernet(packet,
        sizeof(packet),frame,sizeof(frame),&packet_length));
    TEST_ASSERT_EQUAL_UINT(0U,packet_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(before,packet,sizeof(packet));

    packet_length=999U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_EncodeStationEthernet(packet,
        sizeof(packet),frame,SIZE_MAX,&packet_length));
    TEST_ASSERT_EQUAL_UINT(0U,packet_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(before,packet,sizeof(packet));

    packet_length=999U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_EncodeStationEthernet(packet,23U,
        frame,RW_STA_ETH_MIN_FRAME_SIZE+1U,&packet_length));
    TEST_ASSERT_EQUAL_UINT(0U,packet_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(before,packet,sizeof(packet));
}
static void test_station_ethernet_decode_valid_frame_exact_capacity(void)
{
    static const uint8_t packet[22]={
        14U,0U,0U,0U, 1U,0U,0U,0U,
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,
        0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D
    };
    uint8_t frame[14]={0};
    size_t frame_length=999U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_DecodeStationEthernet(packet,sizeof(packet),
        frame,sizeof(frame),&frame_length));
    TEST_ASSERT_EQUAL_UINT(sizeof(frame),frame_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(packet+RW_STA_ETH_ENVELOPE_SIZE,frame,
                                  sizeof(frame));
}
static void test_station_ethernet_decode_supports_in_place_frame_view(void)
{
    uint8_t packet[22]={
        14U,0U,0U,0U, 1U,0U,0U,0U,
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,
        0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D
    };
    const uint8_t expected[14]={
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,
        0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D
    };
    size_t frame_length=0U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_DecodeStationEthernet(packet,sizeof(packet),
        packet+RW_STA_ETH_ENVELOPE_SIZE,RW_STA_ETH_MIN_FRAME_SIZE,
        &frame_length));
    TEST_ASSERT_EQUAL_UINT(sizeof(expected),frame_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected,
        packet+RW_STA_ETH_ENVELOPE_SIZE,sizeof(expected));
}
static void test_station_ethernet_decode_rejects_small_buffer_without_copy(void)
{
    static const uint8_t packet[22]={
        14U,0U,0U,0U, 1U,0U,0U,0U,
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,
        0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D
    };
    uint8_t guarded[16];
    size_t frame_length=999U;
    memset(guarded,0xA5,sizeof(guarded));
    TEST_ASSERT_EQUAL(RW_RX_TOO_SMALL,Rw_DecodeStationEthernet(packet,
        sizeof(packet),guarded+1U,13U,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    for (size_t i=0U;i<sizeof(guarded);++i)
        TEST_ASSERT_EQUAL_HEX8(0xA5,guarded[i]);
}
static void test_station_ethernet_decode_rejects_bad_envelopes_without_copy(void)
{
    uint8_t packet[RW_PACKET_SIZE]={0};
    uint8_t guarded[RW_STA_ETH_MAX_FRAME_SIZE+2U];
    size_t frame_length=999U;
    packet[0]=14U;
    packet[4]=RW_DATA_TYPE_RESPONSE;
    memset(guarded,0xC7,sizeof(guarded));

    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_DecodeStationEthernet(packet,22U,
        guarded+1U,RW_STA_ETH_MAX_FRAME_SIZE,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    TEST_ASSERT_EQUAL_HEX8(0xC7,guarded[0]);
    TEST_ASSERT_EQUAL_HEX8(0xC7,guarded[sizeof(guarded)-1U]);

    packet[4]=RW_DATA_TYPE_STA_ETH;
    packet[0]=15U; /* Declared payload no longer matches the 14 actual bytes. */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_DecodeStationEthernet(packet,22U,
        guarded+1U,RW_STA_ETH_MAX_FRAME_SIZE,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);

    packet[0]=(uint8_t)(RW_STA_ETH_MIN_FRAME_SIZE-1U);
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,Rw_DecodeStationEthernet(packet,21U,
        guarded+1U,RW_STA_ETH_MAX_FRAME_SIZE,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);

    packet[0]=0xF1U; packet[1]=0x05U; /* 1521 exceeds the protocol maximum. */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_DecodeStationEthernet(packet,
        sizeof(packet),guarded+1U,RW_STA_ETH_MAX_FRAME_SIZE,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    for (size_t i=0U;i<sizeof(guarded);++i)
        TEST_ASSERT_EQUAL_HEX8(0xC7,guarded[i]);
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_DecodeStationEthernet(packet,7U,
        guarded+1U,RW_STA_ETH_MAX_FRAME_SIZE,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_DecodeStationEthernet(packet,
        RW_PACKET_SIZE+1U,guarded+1U,RW_STA_ETH_MAX_FRAME_SIZE,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    for (size_t i=0U;i<sizeof(guarded);++i)
        TEST_ASSERT_EQUAL_HEX8(0xC7,guarded[i]);
}
static void test_station_ethernet_codec_all_lengths_padding_and_capacities(void)
{
    uint8_t frame[RW_STA_ETH_MAX_FRAME_SIZE];
    uint8_t packet[RW_PACKET_SIZE];
    uint8_t decoded[RW_STA_ETH_MAX_FRAME_SIZE];
    uint8_t canary[RW_PACKET_SIZE];
    uint16_t padding_residue_coverage[4]={0U};
    size_t packet_length=0U, decoded_length=0U;
    for (size_t n=RW_STA_ETH_MIN_FRAME_SIZE;
         n<=RW_STA_ETH_MAX_FRAME_SIZE;++n) {
        for (size_t i=0U;i<n;++i) frame[i]=(uint8_t)(i*17U+n);
        frame[12]=0x08U; frame[13]=0x00U;
        const size_t exact=RW_STA_ETH_ENVELOPE_SIZE+n;
        const size_t padded=(exact+3U)&~(size_t)3U;
        ++padding_residue_coverage[exact&3U];
        memset(packet,0xA5,sizeof(packet));
        packet_length=999U;
        TEST_ASSERT_EQUAL(RW_OK,Rw_EncodeStationEthernet(packet,padded,frame,
                                                         n,&packet_length));
        TEST_ASSERT_EQUAL_UINT(exact,packet_length);
        /* Independent little-endian envelope expectations. */
        TEST_ASSERT_EQUAL_UINT8((uint8_t)n,packet[0]);
        TEST_ASSERT_EQUAL_UINT8((uint8_t)(n>>8),packet[1]);
        TEST_ASSERT_EQUAL_UINT8(0U,packet[2]);
        TEST_ASSERT_EQUAL_UINT8(0U,packet[3]);
        TEST_ASSERT_EQUAL_UINT8(1U,packet[4]);
        TEST_ASSERT_EQUAL_UINT8(0U,packet[5]);
        TEST_ASSERT_EQUAL_UINT8(0U,packet[6]);
        TEST_ASSERT_EQUAL_UINT8(0U,packet[7]);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(frame,packet+8U,n);
        for (size_t i=exact;i<padded;++i) TEST_ASSERT_EQUAL_UINT8(0U,packet[i]);

        memset(decoded,0xC3,sizeof(decoded)); decoded_length=0U;
        TEST_ASSERT_EQUAL(RW_OK,Rw_DecodeStationEthernet(packet,exact,decoded,n,
                                                         &decoded_length));
        TEST_ASSERT_EQUAL_UINT(n,decoded_length);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(frame,decoded,n);

        memset(canary,0x5A,sizeof(canary)); packet_length=777U;
        TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
            Rw_EncodeStationEthernet(canary,padded-1U,frame,n,&packet_length));
        TEST_ASSERT_EQUAL_UINT(0U,packet_length);
        for (size_t i=0U;i<sizeof(canary);++i)
            TEST_ASSERT_EQUAL_HEX8(0x5A,canary[i]);

        memset(decoded,0xD7,sizeof(decoded)); decoded_length=777U;
        TEST_ASSERT_EQUAL(RW_RX_TOO_SMALL,
            Rw_DecodeStationEthernet(packet,exact,decoded,n-1U,&decoded_length));
        TEST_ASSERT_EQUAL_UINT(0U,decoded_length);
        TEST_ASSERT_EQUAL_HEX8(0xD7,decoded[0]);
        TEST_ASSERT_EQUAL_HEX8(0xD7,decoded[n-1U]);
    }
    for (size_t residue=0U;residue<4U;++residue)
        TEST_ASSERT_TRUE(padding_residue_coverage[residue] != 0U);
}

static void test_station_ethernet_codec_supports_overlapping_buffers(void)
{
    static const uint8_t expected[15]={
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0A,0x0B,0x08,0x00,0x0E
    };
    uint8_t buffer[40]={0};
    size_t packet_length=0U, frame_length=0U;
    memcpy(buffer+10U,expected,sizeof(expected));
    TEST_ASSERT_EQUAL(RW_OK,Rw_EncodeStationEthernet(buffer,sizeof(buffer),
        buffer+10U,sizeof(expected),&packet_length));
    TEST_ASSERT_EQUAL_UINT(23U,packet_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected,buffer+8U,sizeof(expected));
    TEST_ASSERT_EQUAL(RW_OK,Rw_DecodeStationEthernet(buffer,packet_length,
        buffer+4U,sizeof(expected),&frame_length));
    TEST_ASSERT_EQUAL_UINT(sizeof(expected),frame_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected,buffer+4U,sizeof(expected));
}

static void test_arp_request_matches_fixed_rfc826_ethernet_fixture(void)
{
    /* Independently laid out Ethernet/IPv4 ARP request. The ARP payload has no
     * checksum; Ethernet padding extends the 42-byte protocol frame to 60. */
    static const uint8_t mac[6]={0x02,0x11,0x22,0x33,0x44,0x55};
    static const uint8_t local_ip[4]={192,168,1,20};
    static const uint8_t gateway_ip[4]={192,168,1,1};
    static const uint8_t expected[60]={
        0xFF,0xFF,0xFF,0xFF,0xFF,0xFF, 0x02,0x11,0x22,0x33,0x44,0x55,
        0x08,0x06, 0x00,0x01, 0x08,0x00, 0x06,0x04, 0x00,0x01,
        0x02,0x11,0x22,0x33,0x44,0x55, 192,168,1,20,
        0,0,0,0,0,0, 192,168,1,1,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
    };
    uint8_t frame[60];
    uint8_t envelope[68];
    uint8_t canary[60];
    size_t frame_length=0U, envelope_length=0U;
    memset(frame,0xA5,sizeof(frame));
    TEST_ASSERT_EQUAL(RW_OK,Rw_BuildArpRequest(frame,sizeof(frame),mac,
        local_ip,gateway_ip,&frame_length));
    TEST_ASSERT_EQUAL_UINT(60U,frame_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected,frame,sizeof(expected));
    TEST_ASSERT_EQUAL(RW_OK,Rw_EncodeStationEthernet(envelope,
        sizeof(envelope),frame,frame_length,&envelope_length));
    TEST_ASSERT_EQUAL_UINT(68U,envelope_length);
    TEST_ASSERT_EQUAL_UINT8(60U,envelope[0]);
    TEST_ASSERT_EQUAL_UINT8(RW_DATA_TYPE_STA_ETH,envelope[4]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected,envelope+8U,sizeof(expected));

    memset(canary,0xC3,sizeof(canary));
    frame_length=77U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_BuildArpRequest(canary,
        RW_ARP_MIN_ETHERNET_FRAME_LENGTH-1U,mac,local_ip,gateway_ip,
        &frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    for(size_t i=0U;i<sizeof(canary);++i)
        TEST_ASSERT_EQUAL_HEX8(0xC3,canary[i]);
}

static void test_arp_mac_validation_and_bad_configuration(void)
{
    static const uint8_t valid[6]={0x02,0x11,0x22,0x33,0x44,0x55};
    static const uint8_t zero[6]={0,0,0,0,0,0};
    static const uint8_t broadcast[6]={0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    static const uint8_t multicast[6]={0x01,0,0x5E,0,0,1};
    static const uint8_t local_ip[4]={192,168,1,20};
    static const uint8_t gateway_ip[4]={192,168,1,1};
    uint8_t frame[60];
    size_t length=0U;
    TEST_ASSERT_EQUAL_UINT8(1U,Rw_IsValidUnicastMac(valid));
    TEST_ASSERT_EQUAL_UINT8(0U,Rw_IsValidUnicastMac(zero));
    TEST_ASSERT_EQUAL_UINT8(0U,Rw_IsValidUnicastMac(broadcast));
    TEST_ASSERT_EQUAL_UINT8(0U,Rw_IsValidUnicastMac(multicast));
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,Rw_BuildArpRequest(frame,sizeof(frame),
        multicast,local_ip,gateway_ip,&length));
    TEST_ASSERT_EQUAL_UINT(0U,length);
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,Rw_BuildArpRequest(frame,sizeof(frame),
        valid,(const uint8_t[]){0,0,0,0},gateway_ip,&length));
    TEST_ASSERT_EQUAL_UINT(0U,length);
}

static void test_rfc5227_zero_sender_probe_has_fixed_60_byte_frame(void)
{
    /* Independent RFC 5227 fixture: station MAC 02:11:22:33:44:55 probes
     * 10.179.32.89. SPA and THA are zero; Ethernet frame is padded to 60. */
    static const uint8_t mac[6]={0x02,0x11,0x22,0x33,0x44,0x55};
    static const uint8_t target[4]={10,179,32,89};
    static const uint8_t expected[60]={
        0xFF,0xFF,0xFF,0xFF,0xFF,0xFF, 0x02,0x11,0x22,0x33,0x44,0x55,
        0x08,0x06, 0x00,0x01, 0x08,0x00, 0x06,0x04, 0x00,0x01,
        0x02,0x11,0x22,0x33,0x44,0x55, 0,0,0,0,
        0,0,0,0,0,0, 10,179,32,89,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
    };
    uint8_t frame[60], packet[68], canary[60];
    size_t frame_length=0U, packet_length=0U;
    memset(frame,0xA5,sizeof(frame));
    TEST_ASSERT_EQUAL(RW_OK,Rw_BuildArpProbe(frame,sizeof(frame),mac,target,
                                              &frame_length));
    TEST_ASSERT_EQUAL_UINT(60U,frame_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected,frame,sizeof(expected));
    TEST_ASSERT_EQUAL(RW_OK,Rw_EncodeStationEthernet(packet,sizeof(packet),
        frame,frame_length,&packet_length));
    TEST_ASSERT_EQUAL_UINT(68U,packet_length);
    TEST_ASSERT_EQUAL_UINT8(60U,packet[0]);
    TEST_ASSERT_EQUAL_UINT8(0U,packet[1]);
    TEST_ASSERT_EQUAL_UINT8(RW_DATA_TYPE_STA_ETH,packet[4]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected,packet+RW_STA_ETH_ENVELOPE_SIZE,
                                  sizeof(expected));

    memset(canary,0xC3,sizeof(canary));
    frame_length=99U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_BuildArpProbe(canary,sizeof(canary)-1U,
        mac,target,&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
    for(size_t i=0U;i<sizeof(canary);++i)
        TEST_ASSERT_EQUAL_HEX8(0xC3,canary[i]);
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,Rw_BuildArpProbe(frame,sizeof(frame),mac,
        (const uint8_t[]){0,0,0,0},&frame_length));
    TEST_ASSERT_EQUAL_UINT(0U,frame_length);
}

static void test_rfc5227_probe_reply_matches_gateway_without_board_ip(void)
{
    static const uint8_t station_mac[6]={0x02,0x11,0x22,0x33,0x44,0x55};
    static const uint8_t gateway_mac[6]={0x02,0xAA,0xBB,0xCC,0xDD,0xEE};
    static const uint8_t gateway_ip[4]={10,179,32,89};
    uint8_t packet[52]={0};
    uint8_t matched=0U;
    uint16_t frame_length=0U, ethertype=0U;
    packet[0]=42U; packet[4]=RW_DATA_TYPE_STA_ETH;
    uint8_t *frame=packet+RW_STA_ETH_ENVELOPE_SIZE;
    memcpy(frame,station_mac,6U); memcpy(frame+6U,gateway_mac,6U);
    frame[12]=0x08U; frame[13]=0x06U;
    frame[15]=0x01U; frame[16]=0x08U; frame[17]=0x00U;
    frame[18]=6U; frame[19]=4U; frame[21]=2U;
    memcpy(frame+22U,gateway_mac,6U); memcpy(frame+28U,gateway_ip,4U);
    memcpy(frame+32U,station_mac,6U);
    /* TPA remains 0.0.0.0: RFC 826 reply to the zero-SPA probe. */

    TEST_ASSERT_EQUAL(RW_OK,Rw_MatchArpProbeReplyPacket(packet,50U,
        station_mac,gateway_ip,&matched,&frame_length,&ethertype));
    TEST_ASSERT_EQUAL_UINT8(1U,matched);
    TEST_ASSERT_EQUAL_UINT(42U,frame_length);
    TEST_ASSERT_EQUAL_HEX16(0x0806U,ethertype);

    matched=0U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_MatchArpProbeReplyPacket(packet,sizeof(packet),
        station_mac,gateway_ip,&matched,&frame_length,&ethertype));
    TEST_ASSERT_EQUAL_UINT8(1U,matched); /* Exact 4-byte-rounded zero pad. */

    packet[51]=0x01U;
    matched=1U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_MatchArpProbeReplyPacket(packet,
        sizeof(packet),station_mac,gateway_ip,&matched,&frame_length,
        &ethertype));
    TEST_ASSERT_EQUAL_UINT8(0U,matched);
}

static void test_rfc5227_probe_reply_rejects_wrong_gateway_or_target(void)
{
    static const uint8_t station_mac[6]={0x02,0x11,0x22,0x33,0x44,0x55};
    static const uint8_t gateway_mac[6]={0x02,0xAA,0xBB,0xCC,0xDD,0xEE};
    static const uint8_t gateway_ip[4]={10,179,32,89};
    static const uint8_t other_ip[4]={10,179,32,90};
    uint8_t packet[50]={0};
    uint8_t matched=1U;
    uint16_t frame_length=0U, ethertype=0U;
    packet[0]=42U; packet[4]=RW_DATA_TYPE_STA_ETH;
    uint8_t *frame=packet+RW_STA_ETH_ENVELOPE_SIZE;
    memcpy(frame,station_mac,6U); memcpy(frame+6U,gateway_mac,6U);
    frame[12]=0x08U; frame[13]=0x06U;
    frame[15]=1U; frame[16]=0x08U; frame[17]=0U;
    frame[18]=6U; frame[19]=4U; frame[21]=2U;
    memcpy(frame+22U,gateway_mac,6U); memcpy(frame+28U,other_ip,4U);
    memcpy(frame+32U,station_mac,6U);
    TEST_ASSERT_EQUAL(RW_OK,Rw_MatchArpProbeReplyPacket(packet,sizeof(packet),
        station_mac,gateway_ip,&matched,&frame_length,&ethertype));
    TEST_ASSERT_EQUAL_UINT8(0U,matched);

    memcpy(frame+28U,gateway_ip,4U);
    frame[41]=1U; /* A reply to a nonzero protocol address is not this probe. */
    TEST_ASSERT_EQUAL(RW_OK,Rw_MatchArpProbeReplyPacket(packet,sizeof(packet),
        station_mac,gateway_ip,&matched,&frame_length,&ethertype));
    TEST_ASSERT_EQUAL_UINT8(0U,matched);

    frame[41]=0U;
    frame[6]=0x04U; /* Ethernet source must match ARP sender hardware address. */
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,Rw_MatchArpProbeReplyPacket(packet,
        sizeof(packet),station_mac,gateway_ip,&matched,&frame_length,
        &ethertype));
    TEST_ASSERT_EQUAL_UINT8(0U,matched);
}

static void test_arp_reply_match_accepts_42_byte_frame_and_zero_pad(void)
{
    static const uint8_t station_mac[6]={0x02,0x11,0x22,0x33,0x44,0x55};
    static const uint8_t gateway_mac[6]={0x02,0xAA,0xBB,0xCC,0xDD,0xEE};
    static const uint8_t local_ip[4]={192,168,1,20};
    static const uint8_t gateway_ip[4]={192,168,1,1};
    uint8_t packet[52]={0};
    uint8_t matched=0U;
    uint16_t frame_length=0U, ethertype=0U;

    /* Fixed 42-byte RFC 826 reply: outer length=8+42; no Ethernet min-frame
     * padding is required for receive acceptance when the envelope is exact. */
    packet[0]=42U; packet[4]=RW_DATA_TYPE_STA_ETH;
    uint8_t *frame=packet+RW_STA_ETH_ENVELOPE_SIZE;
    memcpy(frame,station_mac,6U); memcpy(frame+6U,gateway_mac,6U);
    frame[12]=0x08U; frame[13]=0x06U;
    frame[15]=0x01U; frame[16]=0x08U; frame[17]=0x00U;
    frame[18]=6U; frame[19]=4U; frame[21]=2U;
    memcpy(frame+22U,gateway_mac,6U); memcpy(frame+28U,gateway_ip,4U);
    memcpy(frame+32U,station_mac,6U); memcpy(frame+38U,local_ip,4U);

    TEST_ASSERT_EQUAL(RW_OK,Rw_MatchArpReplyPacket(packet,50U,station_mac,
        local_ip,gateway_ip,&matched,&frame_length,&ethertype));
    TEST_ASSERT_EQUAL_UINT8(1U,matched);
    TEST_ASSERT_EQUAL_UINT(42U,frame_length);
    TEST_ASSERT_EQUAL_HEX16(0x0806U,ethertype);

    matched=0U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_MatchArpReplyPacket(packet,sizeof(packet),
        station_mac,local_ip,gateway_ip,&matched,&frame_length,&ethertype));
    TEST_ASSERT_EQUAL_UINT8(1U,matched);
    TEST_ASSERT_EQUAL_UINT(42U,frame_length);

    packet[51]=0x7FU; /* Nonzero rounded-tail byte is malformed. */
    matched=1U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,Rw_MatchArpReplyPacket(packet,
        sizeof(packet),station_mac,local_ip,gateway_ip,&matched,
        &frame_length,&ethertype));
    TEST_ASSERT_EQUAL_UINT8(0U,matched);
}

static void test_arp_reply_rejects_malformed_and_does_not_match_other_peer(void)
{
    static const uint8_t station_mac[6]={0x02,0x11,0x22,0x33,0x44,0x55};
    static const uint8_t gateway_mac[6]={0x02,0xAA,0xBB,0xCC,0xDD,0xEE};
    static const uint8_t local_ip[4]={192,168,1,20};
    static const uint8_t gateway_ip[4]={192,168,1,1};
    uint8_t packet[50]={0};
    uint8_t matched=1U;
    uint16_t frame_length=0U, ethertype=0U;
    packet[0]=42U; packet[4]=RW_DATA_TYPE_STA_ETH;
    uint8_t *frame=packet+RW_STA_ETH_ENVELOPE_SIZE;
    memcpy(frame,station_mac,6U); memcpy(frame+6U,gateway_mac,6U);
    frame[12]=0x08U; frame[13]=0x06U;
    frame[15]=1U; frame[16]=0x08U; frame[17]=0U;
    frame[18]=6U; frame[19]=4U; frame[21]=2U;
    memcpy(frame+22U,gateway_mac,6U);
    memcpy(frame+28U,(const uint8_t[]){192,168,1,2},4U);
    memcpy(frame+32U,station_mac,6U); memcpy(frame+38U,local_ip,4U);
    TEST_ASSERT_EQUAL(RW_OK,Rw_MatchArpReplyPacket(packet,sizeof(packet),
        station_mac,local_ip,gateway_ip,&matched,&frame_length,&ethertype));
    TEST_ASSERT_EQUAL_UINT8(0U,matched);

    packet[0]=41U;
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,Rw_MatchArpReplyPacket(packet,49U,
        station_mac,local_ip,gateway_ip,&matched,&frame_length,&ethertype));
    TEST_ASSERT_EQUAL_UINT8(0U,matched);
    packet[0]=42U;
    frame[18]=5U;
    TEST_ASSERT_EQUAL(RW_BAD_PACKET,Rw_MatchArpReplyPacket(packet,
        sizeof(packet),station_mac,local_ip,gateway_ip,&matched,
        &frame_length,&ethertype));
}

static void test_arp_preflight_validates_phase4_without_srdy_gate(void)
{
    static const uint8_t ready[16]={0x00,0x41,0x04,0x00,0x34,0x12,0,0,
        0xFE,0xDC,0xBA,0x98,0x76,0x54,0x32,0x10};
    uint8_t header[16];
    uint8_t rx_buffers=0U;
    RwHeaderInspection inspection;

    memcpy(header,ready,sizeof(header));
    header[2]=0xA4U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_InspectHeader(header,0x1234U,&inspection));
    TEST_ASSERT_EQUAL(RW_OK,inspection.phase4_status);
    TEST_ASSERT_EQUAL_UINT8(4U,inspection.phase_type);
    TEST_ASSERT_EQUAL_UINT16(0x1234U,inspection.sequence);
    TEST_ASSERT_EQUAL_UINT8(1U,inspection.ready);
    TEST_ASSERT_EQUAL_UINT8(4U,inspection.rx_buffers);
    TEST_ASSERT_EQUAL_UINT8(10U,inspection.tx_buffers);

    TEST_ASSERT_EQUAL(RW_OK,Rw_StationPreflightHeader(ready,0x1234U,
        &rx_buffers));
    TEST_ASSERT_EQUAL_UINT8(4U,rx_buffers);

    memcpy(header,ready,sizeof(header));
    header[2]=0U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_StationPreflightHeader(header,
        0x1234U,&rx_buffers));
    TEST_ASSERT_EQUAL_UINT8(0U,rx_buffers);

    memcpy(header,ready,sizeof(header));
    header[1]=0x40U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_StationPreflightHeader(header,
        0x1234U,&rx_buffers));
    TEST_ASSERT_EQUAL_UINT8(4U,rx_buffers);

    memcpy(header,ready,sizeof(header));
    header[8]^=1U;
    TEST_ASSERT_EQUAL(RW_BAD_HEADER,Rw_StationPreflightHeader(header,
        0x1234U,&rx_buffers));
    TEST_ASSERT_EQUAL_UINT8(0U,rx_buffers);

    TEST_ASSERT_EQUAL_UINT(RW_BAD_SEQUENCE,
        Rw_StationPreflightHeader(ready,0x1235U,&rx_buffers));
}

static void test_arp_probe_is_one_shot_and_timeout_is_wrap_safe(void)
{
    RwArpProbe probe={0};
    const uint32_t started=0xFFFFFF00U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_ArpProbeClaim(&probe));
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_ArpProbeClaim(&probe));
    TEST_ASSERT_EQUAL(RW_OK,Rw_ArpProbeStartWait(&probe,started));
    TEST_ASSERT_EQUAL_UINT8(0U,Rw_ArpProbeExpired(&probe,
        started+RW_ARP_REPLY_TIMEOUT_MS-1U,RW_ARP_REPLY_TIMEOUT_MS));
    TEST_ASSERT_EQUAL_UINT8(1U,Rw_ArpProbeExpired(&probe,
        started+RW_ARP_REPLY_TIMEOUT_MS,RW_ARP_REPLY_TIMEOUT_MS));
    Rw_ArpProbeRecordMatch(&probe);
    TEST_ASSERT_EQUAL_UINT8(0U,Rw_ArpProbeExpired(&probe,
        started+RW_ARP_REPLY_TIMEOUT_MS+1U,RW_ARP_REPLY_TIMEOUT_MS));
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,Rw_ArpProbeStartWait(&probe,123U));
}

static void test_rx_census_counts_frames_runts_padding_lengths_and_ethertypes(void)
{
    RwRxCensus census;
    uint8_t packet[RW_PACKET_SIZE]={0};
    uint8_t usable=1U;
    Rw_RxCensusReset(&census);
    /* Independent 60-byte FCS-stripped Ethernet fixture (IPv4). */
    packet[0]=60U; packet[4]=1U; packet[20]=0x08U; packet[21]=0x00U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_RxCensusObserve(&census,packet,68U,&usable));
    TEST_ASSERT_EQUAL_UINT8(1U,usable);
    TEST_ASSERT_EQUAL_UINT(1U,census.ethernet_frames);
    TEST_ASSERT_EQUAL_UINT(60U,census.minimum_frame_length);
    TEST_ASSERT_EQUAL_UINT(60U,census.maximum_frame_length);
    TEST_ASSERT_EQUAL_UINT(60U,census.total_frame_bytes);
    TEST_ASSERT_EQUAL_UINT(1U,census.ethertype_count);
    TEST_ASSERT_EQUAL_HEX16(0x0800U,census.ethertypes[0].ethertype);
    TEST_ASSERT_EQUAL_UINT(1U,census.ethertypes[0].count);
    TEST_ASSERT_EQUAL_UINT(1U,census.frame_length_bins[0]);

    /* Canonical zero pad on a consistent runt is counted and dropped. */
    memset(packet,0,sizeof(packet));
    packet[0]=14U; packet[4]=1U; packet[20]=0x08U; packet[21]=0x00U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_RxCensusObserve(&census,packet,24U,&usable));
    TEST_ASSERT_EQUAL_UINT8(0U,usable);
    TEST_ASSERT_EQUAL_UINT(1U,census.padded_frames);
    TEST_ASSERT_EQUAL_UINT(2U,census.padding_bytes);
    TEST_ASSERT_EQUAL_UINT(2U,census.ethernet_frames);
    TEST_ASSERT_EQUAL_UINT(1U,census.runt_frames);
    TEST_ASSERT_EQUAL_UINT(2U,census.ethertypes[0].count);

    /* A 59-byte complete-looking frame is still a runt; 60 is accepted. */
    memset(packet,0,sizeof(packet)); packet[0]=59U; packet[4]=1U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_RxCensusObserve(&census,packet,67U,&usable));
    TEST_ASSERT_EQUAL_UINT8(0U,usable);
    TEST_ASSERT_EQUAL_UINT(3U,census.ethernet_frames);
    TEST_ASSERT_EQUAL_UINT(2U,census.runt_frames);

    memset(packet,0,sizeof(packet)); packet[0]=60U; packet[4]=1U;
    packet[20]=0x08U; packet[21]=0x00U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_RxCensusObserve(&census,packet,68U,&usable));
    TEST_ASSERT_EQUAL_UINT8(1U,usable);
    TEST_ASSERT_EQUAL_UINT(4U,census.ethernet_frames);
    TEST_ASSERT_EQUAL_UINT(2U,census.runt_frames);

    /* A structurally short 13-byte packet is also counted and dropped. */
    memset(packet,0,sizeof(packet)); packet[0]=13U; packet[4]=1U;
    TEST_ASSERT_EQUAL(RW_OK,Rw_RxCensusObserve(&census,packet,21U,&usable));
    TEST_ASSERT_EQUAL_UINT8(0U,usable);
    TEST_ASSERT_EQUAL_UINT(5U,census.ethernet_frames);
    TEST_ASSERT_EQUAL_UINT(3U,census.runt_frames);
    TEST_ASSERT_EQUAL_UINT(13U,census.minimum_frame_length);
    TEST_ASSERT_EQUAL_UINT(60U,census.maximum_frame_length);
    TEST_ASSERT_EQUAL_UINT(5U,census.frame_length_bins[0]);
    TEST_ASSERT_EQUAL_UINT(0U,census.frame_length_bins[1]);
}

static void test_rx_census_rejects_inconsistent_padding_and_keeps_bounds(void)
{
    RwRxCensus census;
    uint8_t packet[RW_PACKET_SIZE]={0};
    uint8_t usable=1U;
    Rw_RxCensusReset(&census);
    packet[0]=15U; packet[4]=1U;
    /* exact=23, rounded=24; 22 bytes matches neither boundary. */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_RxCensusObserve(&census,packet,22U,&usable));
    TEST_ASSERT_EQUAL_UINT8(0U,usable);
    TEST_ASSERT_EQUAL_UINT(1U,census.padding_inconsistencies);
    TEST_ASSERT_EQUAL_UINT(0U,census.ethernet_frames);

    packet[0]=14U;
    packet[23]=0x7EU; /* Correct pad length but non-zero padding byte. */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_RxCensusObserve(&census,packet,24U,&usable));
    TEST_ASSERT_EQUAL_UINT(2U,census.padding_inconsistencies);
    TEST_ASSERT_EQUAL_UINT(0U,census.ethernet_frames);
    packet[23]=0U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_RxCensusObserve(&census,packet,sizeof(packet)+1U,&usable));
    packet[0]=0xF1U; packet[1]=0x05U; /* 1521 exceeds supported max. */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_RxCensusObserve(&census,packet,sizeof(packet),&usable));
    TEST_ASSERT_EQUAL_UINT(0U,census.ethernet_frames);
}

static void test_rx_census_tracks_bounded_ethertype_set(void)
{
    RwRxCensus census;
    uint8_t packet[68]={0};
    uint8_t usable=0U;
    Rw_RxCensusReset(&census);
    for (uint16_t i=0U;i<RW_RX_CENSUS_ETHERTYPE_CAPACITY+1U;++i) {
        memset(packet,0,sizeof(packet));
        packet[0]=60U; packet[4]=1U;
        packet[20]=(uint8_t)(i>>8); packet[21]=(uint8_t)i;
        TEST_ASSERT_EQUAL(RW_OK,Rw_RxCensusObserve(&census,packet,68U,&usable));
        TEST_ASSERT_EQUAL_UINT8(1U,usable);
    }
    TEST_ASSERT_EQUAL_UINT(RW_RX_CENSUS_ETHERTYPE_CAPACITY,
                           census.ethertype_count);
    TEST_ASSERT_EQUAL_UINT(1U,census.untracked_ethertype_frames);
    TEST_ASSERT_EQUAL(RW_UNEXPECTED,
        Rw_RxCensusObserve(&census,callback_connected,
                           sizeof(callback_connected),&usable));
    TEST_ASSERT_EQUAL_UINT(RW_RX_CENSUS_ETHERTYPE_CAPACITY,
                           census.ethertype_count);
}

static void test_rx_census_counts_short_arp_ethertypes_and_length_cases(void)
{
    RwRxCensus census;
    uint8_t packet[RW_PACKET_SIZE]={0};
    uint8_t usable=1U;
    const uint16_t lengths[]={14U,42U,59U,60U};
    Rw_RxCensusReset(&census);

    /* Hand-built Ethernet II ARP frames. Byte 12..13 of the frame is at
     * envelope offsets 20..21 and stores EtherType 0x0806 in network order. */
    for (size_t i=0U;i<sizeof(lengths)/sizeof(lengths[0]);++i) {
        memset(packet,0,sizeof(packet));
        packet[0]=(uint8_t)lengths[i];
        packet[4]=RW_DATA_TYPE_STA_ETH;
        packet[20]=0x08U;
        packet[21]=0x06U;
        TEST_ASSERT_EQUAL(RW_OK,Rw_RxCensusObserve(&census,packet,
            RW_STA_ETH_ENVELOPE_SIZE+lengths[i],&usable));
        TEST_ASSERT_EQUAL_UINT8(lengths[i] < 60U ? 0U : 1U,usable);
    }

    TEST_ASSERT_EQUAL_UINT(4U,census.ethernet_frames);
    TEST_ASSERT_EQUAL_UINT(3U,census.runt_frames);
    TEST_ASSERT_EQUAL_UINT(3U,census.non_multiple_of_four_frame_lengths);
    TEST_ASSERT_EQUAL_UINT(1U,census.frames_exactly_42_bytes);
    TEST_ASSERT_EQUAL_UINT(1U,census.frames_exactly_60_bytes);
    TEST_ASSERT_EQUAL_UINT(4U,census.arp_frames);
    TEST_ASSERT_EQUAL_UINT(3U,census.arp_frames_under_60_bytes);
    TEST_ASSERT_EQUAL_UINT(14U,census.minimum_arp_frame_length);
    TEST_ASSERT_EQUAL_UINT(60U,census.maximum_arp_frame_length);
    TEST_ASSERT_EQUAL_UINT(1U,census.ethertype_count);
    TEST_ASSERT_EQUAL_HEX16(0x0806U,census.ethertypes[0].ethertype);
    TEST_ASSERT_EQUAL_UINT(4U,census.ethertypes[0].count);
}

static void test_rx_census_records_first_padding_and_oversize_metadata(void)
{
    RwRxCensus census;
    uint8_t packet[RW_PACKET_SIZE]={0};
    uint8_t usable=1U;
    Rw_RxCensusReset(&census);
    packet[0]=14U; packet[4]=RW_DATA_TYPE_STA_ETH;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_RxCensusObserve(&census,packet,23U,&usable));
    TEST_ASSERT_EQUAL_UINT(RW_RX_CENSUS_BAD_PADDING,census.first_bad_reason);
    TEST_ASSERT_EQUAL_UINT(23U,census.first_bad_rx_length);
    TEST_ASSERT_EQUAL_UINT(14U,census.first_bad_advertised_length);
    TEST_ASSERT_EQUAL_UINT(1U,census.padding_inconsistencies);

    Rw_RxCensusReset(&census);
    packet[0]=0xF1U; packet[1]=0x05U; /* 1521, above the 1520-byte limit. */
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_RxCensusObserve(&census,packet,sizeof(packet),&usable));
    TEST_ASSERT_EQUAL_UINT(1U,census.oversized_frames);
    TEST_ASSERT_EQUAL_UINT(RW_RX_CENSUS_BAD_FRAME_OVERSIZE,
                           census.first_bad_reason);
    TEST_ASSERT_EQUAL_UINT(RW_PACKET_SIZE,census.first_bad_rx_length);
    TEST_ASSERT_EQUAL_UINT(1521U,census.first_bad_advertised_length);

    Rw_RxCensusReset(&census);
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
        Rw_RxCensusObserve(&census,packet,RW_PACKET_SIZE+1U,&usable));
    TEST_ASSERT_EQUAL_UINT(1U,census.oversized_packets);
    TEST_ASSERT_EQUAL_UINT(RW_RX_CENSUS_BAD_PACKET_OVERSIZE,
                           census.first_bad_reason);
    TEST_ASSERT_EQUAL_UINT(RW_PACKET_SIZE+1U,census.first_bad_rx_length);
    TEST_ASSERT_EQUAL_UINT(UINT32_MAX,
                           census.first_bad_advertised_length);
}

static void test_rx_census_counts_callback_event_ids(void)
{
    RwRxCensus census;
    Rw_RxCensusReset(&census);
    Rw_RxCensusRecordCallback(&census,RW_WLAN_EVENT_CONNECT);
    Rw_RxCensusRecordCallback(&census,RW_WLAN_EVENT_CONNECT_FAIL);
    Rw_RxCensusRecordCallback(&census,RW_WLAN_EVENT_DISCONNECT);
    Rw_RxCensusRecordCallback(&census,RW_WLAN_EVENT_SCAN_DONE);
    TEST_ASSERT_EQUAL_UINT(4U,census.callback_events_total);
    TEST_ASSERT_EQUAL_UINT(1U,census.callback_event_1);
    TEST_ASSERT_EQUAL_UINT(1U,census.callback_event_2);
    TEST_ASSERT_EQUAL_UINT(1U,census.callback_event_3);
    TEST_ASSERT_EQUAL_UINT(1U,census.callback_event_other);
}

static void test_join_status_logging_contains_no_private_values(void)
{
    char line[64];
    TEST_ASSERT_EQUAL(RW_OK,Rw_FormatJoinStatus(line,sizeof(line),
                      RW_WIFI_STATE_ASSOCIATING,RW_OK));
    TEST_ASSERT_EQUAL_STRING("RW007 JOIN state=ASSOCIATING status=OK",line);
    TEST_ASSERT_NULL(strstr(line,"TEST"));
    TEST_ASSERT_NULL(strstr(line,"12345678"));
    TEST_ASSERT_NULL(strstr(line,"02:11:22:33:44:55"));

    uint8_t secret_buffer[]={1U,2U,3U,4U,5U};
    Rw_SecureClear(secret_buffer,sizeof(secret_buffer));
    const uint8_t zeros[]={0U,0U,0U,0U,0U};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(zeros,secret_buffer,sizeof(zeros));
}
static void test_ap_selection_diagnostic_reports_only_numeric_metadata(void)
{
    static const uint8_t ssid[]={'T','E','S','T'};
    RwAccessPoint candidate = {0};
    memcpy(candidate.ssid, ssid, sizeof(ssid));
    candidate.ssid_length = sizeof(ssid);
    memcpy(candidate.bssid, test_bssid, sizeof(test_bssid));
    candidate.band = 0x7FFFFFFFUL;
    candidate.datarate = 54000000UL;
    candidate.channel = 6;
    candidate.rssi = -51;
    candidate.security = 0x00400004UL;
    char line[160];
    TEST_ASSERT_EQUAL(RW_OK, Rw_FormatApSelectionDiagnostic(
        line, sizeof(line), RW_AP_SELECT_UNSUPPORTED_BAND, 1U, &candidate));
    TEST_ASSERT_EQUAL_STRING(
        "RW007 JOIN AP sel=UNSUPPORTED_BAND n=1 sec=0x00400004 band=2147483647/0x7FFFFFFF le=FF:FF:FF:7F rate=54000000 ch=6/0x0006 rssi=-51",
        line);
    TEST_ASSERT_NULL(strstr(line, "TEST"));
    TEST_ASSERT_NULL(strstr(line, "02:11:22:33:44:55"));
    TEST_ASSERT_NULL(strstr(line, "12345678"));

    TEST_ASSERT_EQUAL(RW_OK, Rw_FormatApSelectionDiagnostic(
        line, sizeof(line), RW_AP_SELECT_NOT_FOUND, 0U, NULL));
    TEST_ASSERT_EQUAL_STRING(
        "RW007 JOIN AP selection=NOT_FOUND matches=0 band=NA channel=NA security=NA",
        line);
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
    uint16_t advertised_length, phase1_m2s_length;
    uint16_t phase1_seq[RW_MAX_ATTEMPTS];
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
        f->phase1_m2s_length=(uint16_t)(send[6] | ((uint16_t)send[7]<<8));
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
static void test_rx_census_entry_probe_is_one_shot_and_receive_only(void)
{
    RwRxCensus census;
    Fake fake={0};
    RwIo io=make_io(&fake);
    RwTransport state={0};
    uint16_t received=0U;
    Rw_RxCensusReset(&census);

    /* The one-shot claim takes no IRQ or pending input, so an idle entry still
     * performs exactly one probe after reset. */
    TEST_ASSERT_EQUAL_UINT8(1U,Rw_RxCensusClaimEntryProbe(&census));
    TEST_ASSERT_EQUAL_UINT8(0U,Rw_RxCensusClaimEntryProbe(&census));
    memset(tx,0,sizeof(tx));
    TEST_ASSERT_EQUAL(RW_OK,Rw_Exchange(&state,&io,tx,0U,rx,sizeof(rx),
                                       &received));
    TEST_ASSERT_EQUAL_UINT(1U,fake.p1_count);
    TEST_ASSERT_EQUAL_UINT(1U,fake.p2_count);
    TEST_ASSERT_EQUAL_UINT(0U,fake.phase1_m2s_length);
    TEST_ASSERT_EQUAL_UINT(sizeof(response),received);

    /* No IRQ count change with a received packet is reported once. A zero
     * length result or an observed IRQ edge is not counted. */
    Rw_RxCensusRecordExchange(&census,0U,0U,received);
    Rw_RxCensusRecordExchange(&census,4U,4U,0U);
    Rw_RxCensusRecordExchange(&census,4U,5U,received);
    TEST_ASSERT_EQUAL_UINT(1U,census.rx_packets_without_irq);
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
    TEST_ASSERT_EQUAL_UINT(RW_MAX_ATTEMPTS,f.p1_count);
    TEST_ASSERT_EQUAL_UINT(RW_MAX_ATTEMPTS,f.p2_count);
    TEST_ASSERT_EQUAL_UINT(0,f.payload_count);
    TEST_ASSERT_EQUAL_UINT(RW_MAX_ATTEMPTS-1U,f.delays);
    for (unsigned i=0U;i<RW_MAX_ATTEMPTS;++i) {
        TEST_ASSERT_EQUAL_UINT16(f.phase1_seq[i],f.phase2_seq[i]);
        TEST_ASSERT_EQUAL_UINT16(f.phase1_seq[0],f.phase1_seq[i]);
    }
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
    RUN_TEST(test_join_ack_without_connect_stays_unassociated);
    RUN_TEST(test_connect_requires_zero_result_and_empty_value);
    RUN_TEST(test_disconnect_callback_retains_numeric_result_without_reason_semantics);
    RUN_TEST(test_join_attempt_disconnect_then_connect_reaches_connected);
    RUN_TEST(test_join_attempt_connect_only_reaches_connected);
    RUN_TEST(test_join_attempt_provisional_disconnect_does_not_extend_deadline);
    RUN_TEST(test_join_attempt_connect_then_disconnect_is_real_link_loss);
    RUN_TEST(test_join_attempt_connect_fail_after_provisional_disconnect_faults);
    RUN_TEST(test_join_attempt_connect_before_ack_survives_successful_ack);
    RUN_TEST(test_join_attempt_connect_before_failed_ack_forces_fault_and_closes);
    RUN_TEST(test_join_attempt_pre_ack_disconnect_ack_then_connect);
    RUN_TEST(test_join_attempt_connect_without_attempt_or_after_timeout_is_stale);
    RUN_TEST(test_join_attempt_nonzero_connect_result_is_failure);
    RUN_TEST(test_join_attempt_duplicate_connect_is_ignored_and_counted);
    RUN_TEST(test_join_attempt_deadline_is_wrap_safe);
    RUN_TEST(test_join_attempt_claim_is_one_shot);
    RUN_TEST(test_reconnect_policy_backoff_is_bounded_and_wrap_safe);
    RUN_TEST(test_disconnect_closes_old_attempt_and_second_join_recovers);
    RUN_TEST(test_callback_trace_includes_attempt_id_and_provisional_decision);
    RUN_TEST(test_callback_trace_records_order_context_and_privacy_safe_fields);
    RUN_TEST(test_post_disconnect_delayed_connect_is_traced_without_state_change);
    RUN_TEST(test_post_disconnect_no_callbacks_has_explicit_status);
    RUN_TEST(test_post_disconnect_malformed_packet_is_counted_not_a_callback);
    RUN_TEST(test_post_disconnect_window_handles_wrap_and_poll_ceiling);
    RUN_TEST(test_post_disconnect_observation_does_not_rearm_join);
    RUN_TEST(test_callback_trace_is_bounded_and_reports_overflow);
    RUN_TEST(test_scan_callback_parses_only_bounded_non_sensitive_fields);
    RUN_TEST(test_scan_band_values_decode_little_endian_from_rt_wlan_info);
    RUN_TEST(test_selection_does_not_gate_on_scan_band);
    RUN_TEST(test_unexpected_band_diagnostic_matches_scan_record_offsets);
    RUN_TEST(test_hardware_scan_header_fields_and_sequence_rule);
    RUN_TEST(test_scan_callback_80_byte_fixture_metadata);
    RUN_TEST(test_structurally_valid_144_byte_scan_record_uses_fixed_info_prefix);
    RUN_TEST(test_malformed_callback_lengths_and_ssid_are_rejected);
    RUN_TEST(test_scan_summary_caps_ap_count_and_marks_completion);
    RUN_TEST(test_ap_selection_requires_exact_unique_ssid_and_copies_bssid);
    RUN_TEST(test_ap_selection_rejects_ambiguous_or_incomplete_scan);
    RUN_TEST(test_ap_selection_rejects_unsupported_network_fields);
    RUN_TEST(test_station_ethernet_packet_bounds_and_safe_drop_length);
    RUN_TEST(test_station_ethernet_rx_accepts_only_consistent_padding);
    RUN_TEST(test_station_ethernet_encode_golden_envelope_and_padding);
    RUN_TEST(test_station_ethernet_encode_accepts_maximum_frame);
    RUN_TEST(test_station_ethernet_encode_rejects_bad_lengths_and_capacity);
    RUN_TEST(test_station_ethernet_decode_valid_frame_exact_capacity);
    RUN_TEST(test_station_ethernet_decode_supports_in_place_frame_view);
    RUN_TEST(test_station_ethernet_decode_rejects_small_buffer_without_copy);
    RUN_TEST(test_station_ethernet_decode_rejects_bad_envelopes_without_copy);
    RUN_TEST(test_station_ethernet_codec_all_lengths_padding_and_capacities);
    RUN_TEST(test_station_ethernet_codec_supports_overlapping_buffers);
    RUN_TEST(test_arp_request_matches_fixed_rfc826_ethernet_fixture);
    RUN_TEST(test_arp_mac_validation_and_bad_configuration);
    RUN_TEST(test_rfc5227_zero_sender_probe_has_fixed_60_byte_frame);
    RUN_TEST(test_rfc5227_probe_reply_matches_gateway_without_board_ip);
    RUN_TEST(test_rfc5227_probe_reply_rejects_wrong_gateway_or_target);
    RUN_TEST(test_arp_reply_match_accepts_42_byte_frame_and_zero_pad);
    RUN_TEST(test_arp_reply_rejects_malformed_and_does_not_match_other_peer);
    RUN_TEST(test_arp_preflight_validates_phase4_without_srdy_gate);
    RUN_TEST(test_arp_probe_is_one_shot_and_timeout_is_wrap_safe);
    RUN_TEST(test_rx_census_counts_frames_runts_padding_lengths_and_ethertypes);
    RUN_TEST(test_rx_census_rejects_inconsistent_padding_and_keeps_bounds);
    RUN_TEST(test_rx_census_tracks_bounded_ethertype_set);
    RUN_TEST(test_rx_census_counts_short_arp_ethertypes_and_length_cases);
    RUN_TEST(test_rx_census_records_first_padding_and_oversize_metadata);
    RUN_TEST(test_rx_census_counts_callback_event_ids);
    RUN_TEST(test_rx_census_entry_probe_is_one_shot_and_receive_only);
    RUN_TEST(test_join_status_logging_contains_no_private_values);
    RUN_TEST(test_ap_selection_diagnostic_reports_only_numeric_metadata);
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
