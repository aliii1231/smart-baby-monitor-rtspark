#include <unity.h>
#include <string.h>

#include "rw007_lwip_frame.h"
#include "rw007_dhcp_lifecycle.h"
#include "rw007_lwip_link.h"

void setUp(void) {}
void tearDown(void) {}

static void test_tx_requires_connected_state(void)
{
    uint8_t frame[60] = {0};
    uint8_t packet[RW_PACKET_SIZE];
    size_t packet_length = 99U;

    TEST_ASSERT_EQUAL(RW_NOT_READY,
                      RwLwipFrame_EncodeTx(RW_WIFI_STATE_STATION, frame,
                                           sizeof(frame), packet,
                                           sizeof(packet), &packet_length));
    TEST_ASSERT_EQUAL_UINT(0U, packet_length);
    TEST_ASSERT_EQUAL(RW_NOT_READY,
                      RwLwipFrame_DecodeRx(RW_WIFI_STATE_STATION, packet,
                                           sizeof(packet), frame,
                                           sizeof(frame), &packet_length));
    TEST_ASSERT_EQUAL_UINT(0U, packet_length);
}

static void test_tx_pads_short_ethernet_frame_and_clears_spi_tail(void)
{
    uint8_t frame[61];
    uint8_t packet[RW_PACKET_SIZE];
    size_t packet_length = 0U;
    memset(frame, 0x5a, sizeof(frame));
    memset(packet, 0xa5, sizeof(packet));

    TEST_ASSERT_EQUAL(RW_OK,
                      RwLwipFrame_EncodeTx(RW_WIFI_STATE_CONNECTED, frame,
                                           42U, packet,
                                           sizeof(packet), &packet_length));
    TEST_ASSERT_EQUAL_UINT(68U, packet_length);
    TEST_ASSERT_EQUAL_UINT(60U, packet[0]);
    TEST_ASSERT_EQUAL_UINT(RW_DATA_TYPE_STA_ETH, packet[4]);
    TEST_ASSERT_EQUAL_MEMORY(frame, packet + RW_STA_ETH_ENVELOPE_SIZE, 42U);
    for (size_t i = RW_STA_ETH_ENVELOPE_SIZE + 42U;
         i < RW_STA_ETH_ENVELOPE_SIZE + RW_ARP_MIN_ETHERNET_FRAME_LENGTH; ++i)
        TEST_ASSERT_EQUAL_UINT(0U, packet[i]);

    memset(frame, 0x3c, sizeof(frame));
    memset(packet, 0xa5, sizeof(packet));
    TEST_ASSERT_EQUAL(RW_OK,
                      RwLwipFrame_EncodeTx(RW_WIFI_STATE_CONNECTED, frame,
                                           sizeof(frame), packet,
                                           sizeof(packet), &packet_length));
    TEST_ASSERT_EQUAL_UINT(69U, packet_length);
    TEST_ASSERT_EQUAL_UINT(0U, packet[packet_length]);
    TEST_ASSERT_EQUAL_UINT(0U, packet[packet_length + 1U]);
    TEST_ASSERT_EQUAL_UINT(0U, packet[packet_length + 2U]);
}

static void test_tx_rejects_invalid_lengths_without_overread(void)
{
    uint8_t frame[RW_STA_ETH_MAX_FRAME_SIZE];
    uint8_t packet[RW_PACKET_SIZE];
    size_t packet_length = 1U;
    memset(frame, 0, sizeof(frame));

    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
                      RwLwipFrame_EncodeTx(RW_WIFI_STATE_CONNECTED, frame,
                                           RW_STA_ETH_MIN_FRAME_SIZE - 1U,
                                           packet, sizeof(packet),
                                           &packet_length));
    TEST_ASSERT_EQUAL_UINT(0U, packet_length);
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
                      RwLwipFrame_EncodeTx(RW_WIFI_STATE_CONNECTED, frame,
                                           sizeof(frame) + 1U, packet,
                                           sizeof(packet), &packet_length));
}

static void test_tx_rejects_insufficient_packet_capacity(void)
{
    uint8_t frame[60] = {0};
    uint8_t packet[16];
    size_t packet_length = 1U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
                      RwLwipFrame_EncodeTx(RW_WIFI_STATE_CONNECTED, frame,
                                           sizeof(frame), packet,
                                           sizeof(packet), &packet_length));
    TEST_ASSERT_EQUAL_UINT(0U, packet_length);
}

static void test_rx_validates_envelope_before_copy(void)
{
    static const uint8_t packet[68] = {
        60, 0, 0, 0, RW_DATA_TYPE_STA_ETH, 0, 0, 0,
        [8] = 0x02, [9] = 0x11, [10] = 0x22, [11] = 0x33,
        [12] = 0x44, [13] = 0x55
    };
    uint8_t frame[60];
    size_t frame_length = 0U;

    TEST_ASSERT_EQUAL(RW_NOT_READY,
                      RwLwipFrame_DecodeRx(RW_WIFI_STATE_DISCONNECTED, packet,
                                           sizeof(packet), frame, sizeof(frame),
                                           &frame_length));
    TEST_ASSERT_EQUAL_UINT(0U, frame_length);
    TEST_ASSERT_EQUAL(RW_OK,
                      RwLwipFrame_DecodeRx(RW_WIFI_STATE_CONNECTED, packet,
                                           sizeof(packet), frame, sizeof(frame),
                                           &frame_length));
    TEST_ASSERT_EQUAL_UINT(60U, frame_length);
    TEST_ASSERT_EQUAL_UINT8(0x02, frame[0]);

    memset(frame, 0x7b, sizeof(frame));
    TEST_ASSERT_EQUAL(RW_RX_TOO_SMALL,
                      RwLwipFrame_DecodeRx(RW_WIFI_STATE_CONNECTED, packet,
                                           sizeof(packet), frame, 59U,
                                           &frame_length));
    TEST_ASSERT_EQUAL_UINT(0U, frame_length);
    TEST_ASSERT_EQUAL_UINT8(0x7b, frame[0]);

    uint8_t malformed[sizeof(packet)];
    memcpy(malformed, packet, sizeof(packet));
    malformed[0] = 61U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH,
                      RwLwipFrame_DecodeRx(RW_WIFI_STATE_CONNECTED, malformed,
                                           sizeof(malformed), frame,
                                           sizeof(frame), &frame_length));
}

static void test_rx_classifies_ethernet_and_callbacks(void)
{
    static const uint8_t ethernet[68] = {
        60, 0, 0, 0, RW_DATA_TYPE_STA_ETH, 0, 0, 0,
        [8] = 0x02, [9] = 0x11, [10] = 0x22, [11] = 0x33,
        [12] = 0x44, [13] = 0x55
    };
    static const uint8_t connected_callback[20] = {
        12, 0, 0, 0, RW_DATA_TYPE_CALLBACK, 0, 0, 0,
        RW_WLAN_EVENT_CONNECT, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    uint8_t malformed[sizeof(connected_callback)];
    RwLwipRxKind kind;
    RwCallback callback;
    size_t frame_length = 0U;

    TEST_ASSERT_EQUAL(RW_OK, RwLwipFrame_ClassifyRx(
        ethernet, sizeof(ethernet), &kind, &frame_length, &callback));
    TEST_ASSERT_EQUAL(RW_LWIP_RX_STATION_ETHERNET, kind);
    TEST_ASSERT_EQUAL_UINT(60U, frame_length);

    TEST_ASSERT_EQUAL(RW_OK, RwLwipFrame_ClassifyRx(
        connected_callback, sizeof(connected_callback), &kind, &frame_length,
        &callback));
    TEST_ASSERT_EQUAL(RW_LWIP_RX_CALLBACK, kind);
    TEST_ASSERT_EQUAL(RW_CALLBACK_CONNECTED, callback.kind);
    TEST_ASSERT_EQUAL_UINT(0U, frame_length);

    memcpy(malformed, connected_callback, sizeof(malformed));
    malformed[0] = 11U;
    TEST_ASSERT_EQUAL(RW_BAD_LENGTH, RwLwipFrame_ClassifyRx(
        malformed, sizeof(malformed), &kind, &frame_length, &callback));
    TEST_ASSERT_EQUAL(RW_LWIP_RX_INVALID, kind);
}

static void test_dhcp_ethernet_reply_survives_frame_adapter(void)
{
    uint8_t frame[286] = {0};
    uint8_t packet[RW_PACKET_SIZE];
    uint8_t decoded[sizeof(frame)];
    size_t packet_length = 0U;
    size_t decoded_length = 0U;
    size_t classified_length = 0U;
    RwLwipRxKind kind;
    RwCallback callback;

    frame[12] = 0x08U;
    frame[13] = 0x00U;
    frame[14] = 0x45U;
    frame[16] = 0x01U;
    frame[17] = 0x10U;
    frame[23] = 17U;
    frame[34] = 0x00U;
    frame[35] = 67U;
    frame[36] = 0x00U;
    frame[37] = 68U;
    frame[38] = 0x00U;
    frame[39] = 0xfcU;
    frame[42] = 2U;

    TEST_ASSERT_EQUAL(RW_OK, RwLwipFrame_EncodeTx(
        RW_WIFI_STATE_CONNECTED, frame, sizeof(frame), packet,
        sizeof(packet), &packet_length));
    TEST_ASSERT_EQUAL(RW_OK, RwLwipFrame_ClassifyRx(
        packet, packet_length, &kind, &classified_length, &callback));
    TEST_ASSERT_EQUAL(RW_LWIP_RX_STATION_ETHERNET, kind);
    TEST_ASSERT_EQUAL_UINT(sizeof(frame), classified_length);
    TEST_ASSERT_EQUAL(RW_OK, RwLwipFrame_DecodeRx(
        RW_WIFI_STATE_CONNECTED, packet, packet_length, decoded,
        sizeof(decoded), &decoded_length));
    TEST_ASSERT_EQUAL_UINT(sizeof(frame), decoded_length);
    TEST_ASSERT_EQUAL_UINT8(67U, decoded[35]);
    TEST_ASSERT_EQUAL_UINT8(68U, decoded[37]);
    TEST_ASSERT_EQUAL_UINT8(2U, decoded[42]);
}

static void test_dhcp_start_requires_association_and_applied_link(void)
{
    RwDhcpLifecycle lifecycle;
    RwDhcpLifecycle_Init(&lifecycle);

    TEST_ASSERT_EQUAL_UINT8(0U, RwDhcpLifecycle_CanStart(&lifecycle, 0U, 0U));
    TEST_ASSERT_EQUAL_UINT8(0U, RwDhcpLifecycle_CanStart(&lifecycle, 1U, 0U));
    TEST_ASSERT_EQUAL_UINT8(0U, RwDhcpLifecycle_CanStart(&lifecycle, 0U, 1U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwDhcpLifecycle_CanStart(&lifecycle, 1U, 1U));

    RwDhcpLifecycle_Begin(&lifecycle, 100U, 30000U);
    TEST_ASSERT_EQUAL_UINT8(0U, RwDhcpLifecycle_CanStart(&lifecycle, 1U, 1U));
    RwDhcpLifecycle_SetBound(&lifecycle, 0xc0a80164U, 0xffffff00U,
                             0xc0a80101U);
    TEST_ASSERT_EQUAL_UINT8(0U, RwDhcpLifecycle_CanStart(&lifecycle, 1U, 1U));
    RwDhcpLifecycle_Disconnect(&lifecycle);
    TEST_ASSERT_EQUAL_UINT8(1U, RwDhcpLifecycle_CanStart(&lifecycle, 1U, 1U));
}

static void test_dhcp_timeout_is_bounded_and_wrap_safe(void)
{
    RwDhcpLifecycle lifecycle;
    const uint32_t started = UINT32_MAX - 10000U;
    RwDhcpLifecycle_Init(&lifecycle);
    RwDhcpLifecycle_Begin(&lifecycle, started, 30000U);

    TEST_ASSERT_EQUAL_UINT8(0U, RwDhcpLifecycle_TimeoutExpired(
        &lifecycle, started + 29999U));
    TEST_ASSERT_EQUAL_UINT8(0U, RwDhcpLifecycle_MarkTimedOut(
        &lifecycle, started + 29999U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwDhcpLifecycle_TimeoutExpired(
        &lifecycle, started + 30000U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwDhcpLifecycle_MarkTimedOut(
        &lifecycle, started + 30000U));
    TEST_ASSERT_EQUAL(RW_DHCP_STATE_TIMED_OUT, lifecycle.state);
    TEST_ASSERT_EQUAL_UINT32(0U, lifecycle.ipv4);
    TEST_ASSERT_EQUAL_UINT8(0U, RwDhcpLifecycle_TimeoutExpired(
        &lifecycle, started + 60000U));
}

static void test_dhcp_start_failure_and_timeout_retry_without_duplicate_timer(void)
{
    RwDhcpLifecycle lifecycle;
    RwDhcpLifecycle_Init(&lifecycle);
    RwDhcpLifecycle_MarkStartFailed(&lifecycle, -1);
    TEST_ASSERT_EQUAL_UINT8(1U,
        RwDhcpLifecycle_CanRetry(&lifecycle, 1U, 1U));
    TEST_ASSERT_EQUAL_UINT32(1000U,
        RwDhcpLifecycle_ScheduleRetry(&lifecycle, 100U));
    TEST_ASSERT_EQUAL_UINT8(0U,
        RwDhcpLifecycle_CanRetry(&lifecycle, 1U, 1U));
    TEST_ASSERT_EQUAL_UINT32(0U,
        RwDhcpLifecycle_ScheduleRetry(&lifecycle, 100U));

    RwDhcpLifecycle_RetryFired(&lifecycle);
    TEST_ASSERT_EQUAL_UINT8(1U,
        RwDhcpLifecycle_CanRetry(&lifecycle, 1U, 1U));
    RwDhcpLifecycle_Begin(&lifecycle, 1200U, 30000U);
    TEST_ASSERT_EQUAL_UINT8(0U,
        RwDhcpLifecycle_CanRetry(&lifecycle, 1U, 1U));
    TEST_ASSERT_EQUAL_UINT8(1U,
        RwDhcpLifecycle_MarkTimedOut(&lifecycle, 31200U));
    TEST_ASSERT_EQUAL_UINT32(2000U,
        RwDhcpLifecycle_ScheduleRetry(&lifecycle, 31200U));
    RwDhcpLifecycle_RetryFired(&lifecycle);
    RwDhcpLifecycle_SetBound(&lifecycle, 0xc0a80164U, 0xffffff00U,
                             0xc0a80101U);
    RwDhcpLifecycle_MarkStartFailed(&lifecycle, -2);
    TEST_ASSERT_EQUAL_UINT32(1000U,
        RwDhcpLifecycle_ScheduleRetry(&lifecycle, 40000U));
    RwDhcpLifecycle_Disconnect(&lifecycle);
    TEST_ASSERT_EQUAL_UINT8(1U,
        RwDhcpLifecycle_CanStart(&lifecycle, 1U, 1U));
    TEST_ASSERT_EQUAL_UINT8(0U, lifecycle.retry_pending);
}

static void test_dhcp_disconnect_clears_lease_and_cancels_deadline(void)
{
    RwDhcpLifecycle lifecycle;
    RwDhcpLifecycle_Init(&lifecycle);
    RwDhcpLifecycle_Begin(&lifecycle, 100U, 30000U);
    RwDhcpLifecycle_SetBound(&lifecycle, 0xc0a80164U, 0xffffff00U,
                             0xc0a80101U);
    TEST_ASSERT_EQUAL_UINT8(1U, RwDhcpLifecycle_AddressLost(
        &lifecycle, 1000U, 30000U));
    TEST_ASSERT_EQUAL(RW_DHCP_STATE_REACQUIRING, lifecycle.state);
    TEST_ASSERT_EQUAL_UINT32(0U, lifecycle.ipv4);
    TEST_ASSERT_EQUAL_UINT8(1U, RwDhcpLifecycle_TimeoutExpired(
        &lifecycle, 31000U));

    RwDhcpLifecycle_Disconnect(&lifecycle);
    TEST_ASSERT_EQUAL(RW_DHCP_STATE_DISCONNECTED, lifecycle.state);
    TEST_ASSERT_EQUAL_UINT32(0U, lifecycle.ipv4);
    TEST_ASSERT_EQUAL_UINT32(0U, lifecycle.netmask);
    TEST_ASSERT_EQUAL_UINT32(0U, lifecycle.gateway);
    TEST_ASSERT_EQUAL_UINT8(0U, RwDhcpLifecycle_TimeoutExpired(
        &lifecycle, 40000U));
}

static void test_disconnect_immediately_closes_requested_link_gate(void)
{
    RwLwipLinkState link = {0};
    uint8_t callback_request;

    RwLwipLinkState_Request(&link, 1U);
    TEST_ASSERT_EQUAL_UINT8(1U, RwLwipLinkState_Requested(&link));
    TEST_ASSERT_EQUAL_UINT8(0U, RwLwipLinkState_Applied(&link));
    RwLwipLinkState_Request(&link, 0U);
    TEST_ASSERT_EQUAL_UINT8(0U, RwLwipLinkState_Requested(&link));

    /* A delayed callback observes the newest request before applying it. */
    callback_request = RwLwipLinkState_Requested(&link);
    RwLwipLinkState_SetApplied(&link, callback_request);
    TEST_ASSERT_EQUAL_UINT8(0U, RwLwipLinkState_Applied(&link));

    RwLwipLinkState_Request(&link, 1U);
    callback_request = RwLwipLinkState_Requested(&link);
    RwLwipLinkState_Request(&link, 0U);
    RwLwipLinkState_SetApplied(&link, callback_request);
    TEST_ASSERT_EQUAL_UINT8(0U, RwLwipLinkState_Requested(&link));
    TEST_ASSERT_EQUAL_UINT8(1U, RwLwipLinkState_Applied(&link));
    callback_request = RwLwipLinkState_Requested(&link);
    RwLwipLinkState_SetApplied(&link, callback_request);
    TEST_ASSERT_EQUAL_UINT8(0U, RwLwipLinkState_Applied(&link));
}

static void test_association_and_disconnect_gate_frame_encoding(void)
{
    uint8_t frame[60] = {0};
    uint8_t packet[RW_PACKET_SIZE];
    size_t packet_length = 0U;
    RwWifiState state = RW_WIFI_STATE_STATION;
    RwJoinAttempt attempt = {0};
    RwCallback connected = {.kind = RW_CALLBACK_CONNECTED};
    RwCallback disconnected = {.kind = RW_CALLBACK_DISCONNECTED};

    TEST_ASSERT_EQUAL(RW_OK, Rw_WifiBeginAssociation(&state));
    TEST_ASSERT_EQUAL(RW_OK, Rw_JoinAttemptBegin(&attempt, 1U, 15000U));
    TEST_ASSERT_EQUAL(RW_OK, Rw_JoinAttemptApply(
        &attempt, &state, &connected, 10U, NULL));
    TEST_ASSERT_EQUAL(RW_OK, Rw_JoinAttemptAck(&attempt, &state, RW_OK, 11U));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_CONNECTED, state);
    TEST_ASSERT_EQUAL(RW_OK, RwLwipFrame_EncodeTx(
        state, frame, sizeof(frame), packet, sizeof(packet), &packet_length));

    TEST_ASSERT_EQUAL(RW_OK, Rw_JoinAttemptApply(
        &attempt, &state, &disconnected, 20U, NULL));
    TEST_ASSERT_EQUAL(RW_WIFI_STATE_DISCONNECTED, state);
    TEST_ASSERT_EQUAL(RW_NOT_READY, RwLwipFrame_EncodeTx(
        state, frame, sizeof(frame), packet, sizeof(packet), &packet_length));
    TEST_ASSERT_EQUAL_UINT(0U, packet_length);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_tx_requires_connected_state);
    RUN_TEST(test_tx_pads_short_ethernet_frame_and_clears_spi_tail);
    RUN_TEST(test_tx_rejects_invalid_lengths_without_overread);
    RUN_TEST(test_tx_rejects_insufficient_packet_capacity);
    RUN_TEST(test_rx_validates_envelope_before_copy);
    RUN_TEST(test_rx_classifies_ethernet_and_callbacks);
    RUN_TEST(test_dhcp_ethernet_reply_survives_frame_adapter);
    RUN_TEST(test_dhcp_start_requires_association_and_applied_link);
    RUN_TEST(test_dhcp_timeout_is_bounded_and_wrap_safe);
    RUN_TEST(test_dhcp_start_failure_and_timeout_retry_without_duplicate_timer);
    RUN_TEST(test_dhcp_disconnect_clears_lease_and_cancels_deadline);
    RUN_TEST(test_disconnect_immediately_closes_requested_link_gate);
    RUN_TEST(test_association_and_disconnect_gate_frame_encoding);
    return UNITY_END();
}
