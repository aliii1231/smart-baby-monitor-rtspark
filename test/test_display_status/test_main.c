#include <unity.h>
#include <string.h>

#include "display_status.h"

static DisplayStatus status;
static char lines[DISPLAY_STATUS_ROW_COUNT][DISPLAY_STATUS_LINE_CAPACITY];

void setUp(void)
{
    DisplayStatus_Init(&status);
    DisplayStatus_Format(&status, 0U, lines);
}

void tearDown(void) {}

static void FormatAt(uint32_t now_ms)
{
    DisplayStatus_Format(&status, now_ms, lines);
}

void test_initial_display_is_explicitly_unavailable(void)
{
    TEST_ASSERT_EQUAL_STRING("TEMP: -- C", lines[1]);
    TEST_ASSERT_EQUAL_STRING("HUMIDITY: -- %", lines[2]);
    TEST_ASSERT_EQUAL_STRING("AMBIENT: -- LX", lines[3]);
    TEST_ASSERT_EQUAL_STRING("WIFI: UNKNOWN", lines[4]);
    TEST_ASSERT_EQUAL_STRING("NET:WAIT AUD:WAIT", lines[5]);
    TEST_ASSERT_EQUAL_STRING("SYS:FAULT", lines[6]);
    TEST_ASSERT_EQUAL_STRING("CRY:UNAVAILABLE", lines[7]);
}

void test_sensor_values_format_with_units_and_fixed_precision(void)
{
    DisplayStatus_SetEnvironment(&status, 1, 2450, 5510U, 1000U);
    DisplayStatus_SetLight(&status, 1, 1234U, 1000U);
    FormatAt(2000U);
    TEST_ASSERT_EQUAL_STRING("TEMP: 24.50 C", lines[1]);
    TEST_ASSERT_EQUAL_STRING("HUMIDITY: 55.10 %", lines[2]);
    TEST_ASSERT_EQUAL_STRING("AMBIENT: 12 LX", lines[3]);
}

void test_negative_temperature_and_full_humidity_range_format(void)
{
    DisplayStatus_SetEnvironment(&status, 1, -1250, 10000U, 1000U);
    FormatAt(1000U);
    TEST_ASSERT_EQUAL_STRING("TEMP: -12.50 C", lines[1]);
    TEST_ASSERT_EQUAL_STRING("HUMIDITY: 100.00 %", lines[2]);
}

void test_invalid_or_failed_sensor_readings_show_fault(void)
{
    DisplayStatus_SetEnvironment(&status, 1, 8501, 2000U, 1000U);
    DisplayStatus_SetLight(&status, 1, 2359261U, 1000U);
    FormatAt(1000U);
    TEST_ASSERT_EQUAL_STRING("TEMP: FAULT", lines[1]);
    TEST_ASSERT_EQUAL_STRING("HUMIDITY: FAULT", lines[2]);
    TEST_ASSERT_EQUAL_STRING("AMBIENT: FAULT", lines[3]);

    DisplayStatus_SetEnvironment(&status, 0, 2500, 5000U, 2000U);
    DisplayStatus_SetLight(&status, 0, 100U, 2000U);
    FormatAt(2000U);
    TEST_ASSERT_EQUAL_STRING("TEMP: FAULT", lines[1]);
    TEST_ASSERT_EQUAL_STRING("AMBIENT: FAULT", lines[3]);
}

void test_stale_sensor_and_audio_values_are_not_displayed_as_current(void)
{
    DisplayStatus_SetEnvironment(&status, 1, 2000, 4000U, 1000U);
    DisplayStatus_SetLight(&status, 1, 1000U, 1000U);
    DisplayStatus_SetMonitor(&status, DISPLAY_MONITOR_READY, 1000U);
    FormatAt(8000U);
    TEST_ASSERT_EQUAL_STRING("TEMP: STALE", lines[1]);
    TEST_ASSERT_EQUAL_STRING("HUMIDITY: STALE", lines[2]);
    TEST_ASSERT_EQUAL_STRING("AMBIENT: STALE", lines[3]);
    TEST_ASSERT_EQUAL_STRING("NET:WAIT AUD:STALE", lines[5]);
}

void test_wifi_and_audio_status_transitions_are_visible(void)
{
    DisplayStatus_SetWifi(&status, DISPLAY_WIFI_CONNECTING);
    DisplayStatus_SetMonitor(&status, DISPLAY_MONITOR_READY, 1000U);
    DisplayStatus_SetNetwork(&status, DISPLAY_NETWORK_DHCP, 1000U);
    FormatAt(1500U);
    TEST_ASSERT_EQUAL_STRING("WIFI: CONNECTING", lines[4]);
    TEST_ASSERT_EQUAL_STRING("NET:WAIT AUD:READY", lines[5]);

    DisplayStatus_SetWifi(&status, DISPLAY_WIFI_CONNECTED);
    DisplayStatus_SetNetwork(&status, DISPLAY_NETWORK_READY, 2000U);
    DisplayStatus_SetMonitor(&status, DISPLAY_MONITOR_WARNING, 2000U);
    FormatAt(2500U);
    TEST_ASSERT_EQUAL_STRING("WIFI: CONNECTED", lines[4]);
    TEST_ASSERT_EQUAL_STRING("NET:BOUND AUD:WARN", lines[5]);

    DisplayStatus_SetWifi(&status, DISPLAY_WIFI_DISCONNECTED);
    DisplayStatus_SetNetwork(&status, DISPLAY_NETWORK_DISCONNECTED, 3000U);
    DisplayStatus_SetMonitor(&status, DISPLAY_MONITOR_FAULT, 3000U);
    FormatAt(3500U);
    TEST_ASSERT_EQUAL_STRING("WIFI: DISCONNECTED", lines[4]);
    TEST_ASSERT_EQUAL_STRING("NET:DOWN AUD:FAULT", lines[5]);
}

void test_invalid_status_enums_fail_to_unknown_state(void)
{
    DisplayStatus_SetWifi(&status, (DisplayWifiState)99);
    DisplayStatus_SetMonitor(&status, (DisplayMonitorState)99, 1000U);
    DisplayStatus_SetNetwork(&status, (DisplayNetworkState)99, 1000U);
    FormatAt(1000U);
    TEST_ASSERT_EQUAL_STRING("WIFI: UNKNOWN", lines[4]);
    TEST_ASSERT_EQUAL_STRING("NET:WAIT AUD:WAIT", lines[5]);
}

void test_all_lines_are_terminated_and_cry_detection_stays_unavailable(void)
{
    FormatAt(0U);
    for (uint8_t row = 0U; row < DISPLAY_STATUS_ROW_COUNT; ++row)
        TEST_ASSERT_LESS_OR_EQUAL(DISPLAY_STATUS_LINE_CAPACITY - 1U,
                                  strlen(lines[row]));
    TEST_ASSERT_EQUAL_STRING("CRY:UNAVAILABLE", lines[7]);
    TEST_ASSERT_NULL(strstr(lines[5], "NORMAL"));
    TEST_ASSERT_NULL(strstr(lines[5], "SAFE"));
}

void test_local_control_state_and_mute_are_reported_separately_from_cry(void)
{
    DisplayStatus_SetLocalControls(&status, LOCAL_STATE_NORMAL, 0U, 0U,
                                   0U, 1U, 0U);
    DisplayStatus_SetNetwork(&status, DISPLAY_NETWORK_READY, 1000U);
    DisplayStatus_SetMonitor(&status, DISPLAY_MONITOR_READY, 1000U);
    FormatAt(1500U);
    TEST_ASSERT_EQUAL_STRING("SYS:NORMAL MUTE:ON", lines[6]);
    TEST_ASSERT_EQUAL_STRING("CRY:UNAVAILABLE", lines[7]);

    DisplayStatus_SetLocalControls(&status, LOCAL_STATE_ALERT, 0U, 9U,
                                   1U, 1U, 0U);
    FormatAt(1600U);
    TEST_ASSERT_EQUAL_STRING("SYS:ALERT ACK", lines[6]);
    TEST_ASSERT_EQUAL_STRING("CRY:UNAVAILABLE", lines[7]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_initial_display_is_explicitly_unavailable);
    RUN_TEST(test_sensor_values_format_with_units_and_fixed_precision);
    RUN_TEST(test_negative_temperature_and_full_humidity_range_format);
    RUN_TEST(test_invalid_or_failed_sensor_readings_show_fault);
    RUN_TEST(test_stale_sensor_and_audio_values_are_not_displayed_as_current);
    RUN_TEST(test_wifi_and_audio_status_transitions_are_visible);
    RUN_TEST(test_invalid_status_enums_fail_to_unknown_state);
    RUN_TEST(test_all_lines_are_terminated_and_cry_detection_stays_unavailable);
    RUN_TEST(test_local_control_state_and_mute_are_reported_separately_from_cry);
    return UNITY_END();
}
