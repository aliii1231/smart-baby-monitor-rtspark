#include <unity.h>

#include "rw007_tcp_lifecycle.h"

void setUp(void) {}
void tearDown(void) {}

static void test_start_requires_association_link_and_dhcp_lease(void)
{
    TEST_ASSERT_EQUAL_UINT8(0U, RwTcpLifecycle_CanStart(0U, 0U, 0U));
    TEST_ASSERT_EQUAL_UINT8(0U, RwTcpLifecycle_CanStart(1U, 0U, 1U));
    TEST_ASSERT_EQUAL_UINT8(0U, RwTcpLifecycle_CanStart(1U, 1U, 0U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_CanStart(1U, 1U, 1U));
}

static void test_successful_transaction_cleans_up_pcb_ownership(void)
{
    RwTcpLifecycle lifecycle;
    RwTcpLifecycle_Init(&lifecycle);

    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Begin(&lifecycle, 100U, 17U));
    RwTcpLifecycle_SetPcbOwned(&lifecycle, 1U);
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Connected(&lifecycle, 200U));
    TEST_ASSERT_EQUAL(RW_TCP_STATE_SENDING, lifecycle.state);
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_AddRxBytes(&lifecycle, 210U, 8U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_AddTxAcked(&lifecycle, 220U, 8U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_AddRxBytes(&lifecycle, 230U, 9U));
    TEST_ASSERT_EQUAL(RW_TCP_STATE_SENDING, lifecycle.state);
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_AddTxAcked(&lifecycle, 240U, 9U));
    TEST_ASSERT_EQUAL(RW_TCP_STATE_CLOSING, lifecycle.state);
    TEST_ASSERT_EQUAL_UINT32(17U, lifecycle.tx_bytes);
    TEST_ASSERT_EQUAL_UINT32(17U, lifecycle.rx_bytes);
    TEST_ASSERT_EQUAL_UINT8(1U, lifecycle.pcb_owned);

    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_PeerClosed(&lifecycle));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_CloseQueued(&lifecycle));
    TEST_ASSERT_EQUAL(RW_TCP_STATE_COMPLETE, lifecycle.state);
    TEST_ASSERT_EQUAL_UINT8(0U, lifecycle.pcb_owned);
}

static void test_phase_timeouts_are_bounded_and_wrap_safe(void)
{
    RwTcpLifecycle lifecycle;
    const uint32_t started = UINT32_MAX - 4000U;
    RwTcpLifecycle_Init(&lifecycle);

    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Begin(&lifecycle, started, 17U));
    TEST_ASSERT_EQUAL_UINT8(0U, RwTcpLifecycle_CheckTimeout(
        &lifecycle, started + 9999U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_CheckTimeout(
        &lifecycle, started + 10000U));
    TEST_ASSERT_EQUAL(RW_TCP_FAILURE_CONNECT_TIMEOUT, lifecycle.failure);
    TEST_ASSERT_EQUAL_UINT8(0U, lifecycle.pcb_owned);
}

static void test_overall_deadline_caps_the_transaction(void)
{
    RwTcpLifecycle lifecycle;
    RwTcpLifecycle_Init(&lifecycle);

    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Begin(&lifecycle, 0U, 17U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Connected(&lifecycle, 1U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_CheckTimeout(&lifecycle, 30000U));
    TEST_ASSERT_EQUAL(RW_TCP_FAILURE_OVERALL_TIMEOUT, lifecycle.failure);
}

static void test_send_receive_and_close_have_separate_deadlines(void)
{
    RwTcpLifecycle lifecycle;

    RwTcpLifecycle_Init(&lifecycle);
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Begin(&lifecycle, 0U, 17U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Connected(&lifecycle, 1U));
    TEST_ASSERT_EQUAL_UINT8(0U, RwTcpLifecycle_CheckTimeout(&lifecycle, 5000U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_CheckTimeout(&lifecycle, 5001U));
    TEST_ASSERT_EQUAL(RW_TCP_FAILURE_SEND_TIMEOUT, lifecycle.failure);

    RwTcpLifecycle_Init(&lifecycle);
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Begin(&lifecycle, 0U, 17U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Connected(&lifecycle, 1U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_AddTxAcked(&lifecycle, 2U, 17U));
    TEST_ASSERT_EQUAL(RW_TCP_STATE_RECEIVING, lifecycle.state);
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_CheckTimeout(&lifecycle, 10002U));
    TEST_ASSERT_EQUAL(RW_TCP_FAILURE_RECEIVE_TIMEOUT, lifecycle.failure);

    RwTcpLifecycle_Init(&lifecycle);
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Begin(&lifecycle, 0U, 17U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Connected(&lifecycle, 1U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_AddTxAcked(&lifecycle, 2U, 17U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_AddRxBytes(&lifecycle, 3U, 17U));
    TEST_ASSERT_EQUAL(RW_TCP_STATE_CLOSING, lifecycle.state);
    TEST_ASSERT_EQUAL_UINT8(0U, RwTcpLifecycle_CheckTimeout(&lifecycle, 5002U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_CheckTimeout(&lifecycle, 5003U));
    TEST_ASSERT_EQUAL(RW_TCP_FAILURE_CLOSE_TIMEOUT, lifecycle.failure);
}

static void test_disconnect_and_invalid_reply_release_owned_resources(void)
{
    RwTcpLifecycle lifecycle;
    RwTcpLifecycle_Init(&lifecycle);
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Begin(&lifecycle, 10U, 17U));
    RwTcpLifecycle_SetPcbOwned(&lifecycle, 1U);
    RwTcpLifecycle_Fail(&lifecycle, RW_TCP_FAILURE_DISCONNECTED, 0);
    TEST_ASSERT_EQUAL(RW_TCP_STATE_FAILED, lifecycle.state);
    TEST_ASSERT_EQUAL(RW_TCP_FAILURE_DISCONNECTED, lifecycle.failure);
    TEST_ASSERT_EQUAL_UINT8(0U, lifecycle.pcb_owned);

    RwTcpLifecycle_Init(&lifecycle);
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Begin(&lifecycle, 10U, 17U));
    TEST_ASSERT_EQUAL_UINT8(1U, RwTcpLifecycle_Connected(&lifecycle, 20U));
    TEST_ASSERT_EQUAL_UINT8(0U, RwTcpLifecycle_AddRxBytes(&lifecycle, 30U, 18U));
    RwTcpLifecycle_SetPcbOwned(&lifecycle, 1U);
    RwTcpLifecycle_Fail(&lifecycle, RW_TCP_FAILURE_BAD_RESPONSE, 0);
    TEST_ASSERT_EQUAL(RW_TCP_FAILURE_BAD_RESPONSE, lifecycle.failure);
    TEST_ASSERT_EQUAL_UINT8(0U, lifecycle.pcb_owned);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_start_requires_association_link_and_dhcp_lease);
    RUN_TEST(test_successful_transaction_cleans_up_pcb_ownership);
    RUN_TEST(test_phase_timeouts_are_bounded_and_wrap_safe);
    RUN_TEST(test_overall_deadline_caps_the_transaction);
    RUN_TEST(test_send_receive_and_close_have_separate_deadlines);
    RUN_TEST(test_disconnect_and_invalid_reply_release_owned_resources);
    return UNITY_END();
}
