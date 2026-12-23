#include <unity.h>

#include "cry_inference_interface.h"
#include "local_controls.h"

static LocalControls controls;
static DisplayStatus healthy_status;

void setUp(void)
{
    DisplayStatus_Init(&healthy_status);
    DisplayStatus_SetEnvironment(&healthy_status, 1, 2200, 4500U, 1000U);
    DisplayStatus_SetLight(&healthy_status, 1, 1000U, 1000U);
    DisplayStatus_SetMotion(&healthy_status, 1, 1000U);
    DisplayStatus_SetMonitor(&healthy_status, DISPLAY_MONITOR_READY, 1000U);
    DisplayStatus_SetWifi(&healthy_status, DISPLAY_WIFI_CONNECTED);
    DisplayStatus_SetNetwork(&healthy_status, DISPLAY_NETWORK_READY, 1000U);
    LocalControls_Init(&controls, 0U, 1000U);
}

void tearDown(void) {}

static void MakeNormal(uint32_t now_ms, LocalControlsSnapshot *snapshot)
{
    LocalControls_Update(&controls,
                         LocalControls_HealthFaults(&healthy_status, now_ms),
                         now_ms, snapshot);
}

void test_active_low_button_levels_decode_to_pressed_mask(void)
{
    TEST_ASSERT_EQUAL_HEX8(0U,
        LocalControls_DecodeActiveLow(LOCAL_BUTTON_ALL_MASK));
    TEST_ASSERT_EQUAL_HEX8(LOCAL_BUTTON_RIGHT_MASK,
        LocalControls_DecodeActiveLow(
            (uint8_t)(LOCAL_BUTTON_ALL_MASK & ~LOCAL_BUTTON_RIGHT_MASK)));
}

void test_button_bounce_does_not_create_press_action(void)
{
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_DOWN_MASK, 1010U, 0U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 1015U, 0U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 1050U, 0U));
}

void test_debounce_emits_one_action_per_press_and_release_rearms(void)
{
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_DOWN_MASK, 1010U, 0U));
    TEST_ASSERT_EQUAL_HEX8(LOCAL_ACTION_TOGGLE_MUTE,
        LocalControls_PollButtons(&controls, LOCAL_BUTTON_DOWN_MASK,
                                  1040U, 0U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_DOWN_MASK, 1100U, 0U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 1110U, 0U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 1140U, 0U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_DOWN_MASK, 1150U, 0U));
    TEST_ASSERT_EQUAL_HEX8(LOCAL_ACTION_TOGGLE_MUTE,
        LocalControls_PollButtons(&controls, LOCAL_BUTTON_DOWN_MASK,
                                  1180U, 0U));
}

void test_startup_held_button_is_ignored_until_release_then_new_press(void)
{
    LocalControls_Init(&controls, LOCAL_BUTTON_LEFT_MASK, 10U);
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_LEFT_MASK, 5000U, 0U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 5010U, 0U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 5040U, 0U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_LEFT_MASK, 5050U, 0U));
    TEST_ASSERT_EQUAL_HEX8(LOCAL_ACTION_ACKNOWLEDGE,
        LocalControls_PollButtons(&controls, LOCAL_BUTTON_LEFT_MASK,
                                  5080U, 0U));
}

void test_startup_held_right_does_not_trigger_wav_long_press(void)
{
    LocalControls_Init(&controls, LOCAL_BUTTON_RIGHT_MASK, 10U);
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_RIGHT_MASK, 5010U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 5020U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 5050U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_RIGHT_MASK, 5060U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_RIGHT_MASK, 5090U, 1U));
    TEST_ASSERT_EQUAL_HEX8(LOCAL_ACTION_WAV_CAPTURE,
        LocalControls_PollButtons(&controls, LOCAL_BUTTON_RIGHT_MASK,
                                  6090U, 1U));
}

void test_missing_or_stale_sensor_audio_and_network_status_is_fault(void)
{
    TEST_ASSERT_NOT_EQUAL(0U, LocalControls_HealthFaults(NULL, 2000U));
    TEST_ASSERT_EQUAL_UINT32(0U,
        LocalControls_HealthFaults(&healthy_status, 2000U));
    TEST_ASSERT_BITS(LOCAL_FAULT_AHT21,
        LocalControls_HealthFaults(&healthy_status, 7000U),
        LOCAL_FAULT_AHT21);

    DisplayStatus_SetMotion(&healthy_status, 0, 2000U);
    TEST_ASSERT_BITS(LOCAL_FAULT_ICM20608,
        LocalControls_HealthFaults(&healthy_status, 2000U),
        LOCAL_FAULT_ICM20608);
    DisplayStatus_SetMotion(&healthy_status, 1, 2000U);
    DisplayStatus_SetNetwork(&healthy_status, DISPLAY_NETWORK_FAULT, 2000U);
    TEST_ASSERT_BITS(LOCAL_FAULT_NETWORK,
        LocalControls_HealthFaults(&healthy_status, 2000U),
        LOCAL_FAULT_NETWORK);
    DisplayStatus_SetNetwork(&healthy_status, DISPLAY_NETWORK_READY, 2000U);
    DisplayStatus_SetMonitor(&healthy_status, DISPLAY_MONITOR_WARNING, 2000U);
    TEST_ASSERT_BITS(LOCAL_FAULT_AUDIO,
        LocalControls_HealthFaults(&healthy_status, 2000U),
        LOCAL_FAULT_AUDIO);
}

void test_normal_outputs_show_system_ready_without_cry_claim(void)
{
    LocalControlsSnapshot snapshot;
    MakeNormal(2000U, &snapshot);
    TEST_ASSERT_EQUAL(LOCAL_STATE_NORMAL, snapshot.state);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.red_on);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.blue_on);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.buzzer_on);
    TEST_ASSERT_EQUAL_UINT32(0U, snapshot.active_alert_id);
}

void test_alert_acknowledgement_silences_only_current_alert_and_keeps_red(void)
{
    LocalControlsSnapshot snapshot;
    MakeNormal(2000U, &snapshot);
    LocalControls_SetValidatedAlert(&controls, 40U, 2100U);
    LocalControls_Update(&controls, 0U, 2100U, &snapshot);
    TEST_ASSERT_EQUAL(LOCAL_STATE_ALERT, snapshot.state);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.red_on);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.buzzer_on);

    LocalControls_ApplyActions(&controls, LOCAL_ACTION_ACKNOWLEDGE, 2110U);
    LocalControls_Update(&controls, 0U, 2110U, &snapshot);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.alert_acknowledged);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.red_on);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.buzzer_on);
}

void test_mute_silences_alert_without_hiding_visual_state(void)
{
    LocalControlsSnapshot snapshot;
    LocalControls_SetValidatedAlert(&controls, 1U, 2000U);
    LocalControls_Update(&controls, 0U, 2000U, &snapshot);
    LocalControls_ApplyActions(&controls, LOCAL_ACTION_TOGGLE_MUTE, 2010U);
    LocalControls_Update(&controls, 0U, 2010U, &snapshot);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.muted);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.red_on);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.buzzer_on);
}

void test_new_alert_resets_acknowledgement_but_same_id_does_not(void)
{
    LocalControlsSnapshot snapshot;
    LocalControls_SetValidatedAlert(&controls, 7U, 2000U);
    LocalControls_Update(&controls, 0U, 2000U, &snapshot);
    LocalControls_ApplyActions(&controls, LOCAL_ACTION_ACKNOWLEDGE, 2010U);
    LocalControls_SetValidatedAlert(&controls, 7U, 2020U);
    LocalControls_Update(&controls, 0U, 2020U, &snapshot);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.alert_acknowledged);

    LocalControls_SetValidatedAlert(&controls, 8U, 2030U);
    LocalControls_Update(&controls, 0U, 2030U, &snapshot);
    TEST_ASSERT_EQUAL_UINT32(8U, snapshot.active_alert_id);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.alert_acknowledged);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.buzzer_on);
}

void test_fault_overrides_alert_and_self_test_outputs(void)
{
    LocalControlsSnapshot snapshot;
    LocalControls_SetValidatedAlert(&controls, 8U, 2000U);
    LocalControls_Update(&controls, LOCAL_FAULT_AUDIO, 2000U, &snapshot);
    TEST_ASSERT_EQUAL(LOCAL_STATE_FAULT, snapshot.state);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.red_on);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.buzzer_on);
    LocalControls_Update(&controls, LOCAL_FAULT_NETWORK, 2250U, &snapshot);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.red_on);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.blue_on);
    LocalControls_ApplyActions(&controls, LOCAL_ACTION_SELF_TEST, 2260U);
    LocalControls_Update(&controls, LOCAL_FAULT_NETWORK, 2260U, &snapshot);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.self_test_active);

    LocalControls_ClearAlert(&controls);
    LocalControls_Update(&controls, 0U, 3000U, &snapshot);
    LocalControls_ApplyActions(&controls, LOCAL_ACTION_SELF_TEST, 3000U);
    LocalControls_Update(&controls, 0U, 3000U, &snapshot);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.self_test_active);
    LocalControls_Update(&controls, LOCAL_FAULT_NETWORK, 3010U, &snapshot);
    TEST_ASSERT_EQUAL(LOCAL_STATE_FAULT, snapshot.state);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.self_test_active);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.buzzer_on);
}

void test_self_test_is_bounded_and_does_not_change_normal_state(void)
{
    LocalControlsSnapshot snapshot;
    MakeNormal(2000U, &snapshot);
    LocalControls_ApplyActions(&controls, LOCAL_ACTION_SELF_TEST, 2100U);
    LocalControls_Update(&controls, 0U, 2100U, &snapshot);
    TEST_ASSERT_EQUAL(LOCAL_STATE_NORMAL, snapshot.state);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.red_on);
    LocalControls_Update(&controls, 0U, 2200U, &snapshot);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.blue_on);
    LocalControls_Update(&controls, 0U, 2300U, &snapshot);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.buzzer_on);
    LocalControls_Update(&controls, 0U, 2500U, &snapshot);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.self_test_active);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.blue_on);
}

void test_self_test_does_not_start_during_active_alert(void)
{
    LocalControlsSnapshot snapshot;
    LocalControls_SetValidatedAlert(&controls, 11U, 2000U);
    LocalControls_Update(&controls, 0U, 2000U, &snapshot);
    LocalControls_ApplyActions(&controls, LOCAL_ACTION_SELF_TEST, 2010U);
    LocalControls_Update(&controls, 0U, 2010U, &snapshot);
    TEST_ASSERT_EQUAL(LOCAL_STATE_ALERT, snapshot.state);
    TEST_ASSERT_EQUAL_UINT8(0U, snapshot.self_test_active);
    TEST_ASSERT_EQUAL_UINT8(1U, snapshot.red_on);
}

void test_wav_profile_uses_long_right_press_and_keeps_short_self_test(void)
{
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_RIGHT_MASK, 1010U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_RIGHT_MASK, 1040U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 1100U, 1U));
    TEST_ASSERT_EQUAL_HEX8(LOCAL_ACTION_SELF_TEST,
        LocalControls_PollButtons(&controls, 0U, 1130U, 1U));

    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_RIGHT_MASK, 1200U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, LOCAL_BUTTON_RIGHT_MASK, 1230U, 1U));
    TEST_ASSERT_EQUAL_HEX8(LOCAL_ACTION_WAV_CAPTURE,
        LocalControls_PollButtons(&controls, LOCAL_BUTTON_RIGHT_MASK,
                                  2230U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 2300U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0U, LocalControls_PollButtons(
        &controls, 0U, 2330U, 1U));
}

void test_disabled_inference_cannot_authorize_cry_alert(void)
{
    CryInferenceInterface inference;
    float score = 0.0f;
    CryInference_Init(&inference, NULL, NULL, 0U);
    TEST_ASSERT_EQUAL(CRY_INFERENCE_DISABLED,
        CryInference_Run(&inference, NULL, 0U, &score));
    TEST_ASSERT_EQUAL_UINT8(0U,
        CryInference_AlertAllowed(&inference, CRY_INFERENCE_DISABLED, 1U));

    LocalControlsSnapshot snapshot;
    LocalControls_Update(&controls, 0U, 2000U, &snapshot);
    TEST_ASSERT_EQUAL(LOCAL_STATE_NORMAL, snapshot.state);
    TEST_ASSERT_EQUAL_UINT32(0U, snapshot.active_alert_id);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_active_low_button_levels_decode_to_pressed_mask);
    RUN_TEST(test_button_bounce_does_not_create_press_action);
    RUN_TEST(test_debounce_emits_one_action_per_press_and_release_rearms);
    RUN_TEST(test_startup_held_button_is_ignored_until_release_then_new_press);
    RUN_TEST(test_startup_held_right_does_not_trigger_wav_long_press);
    RUN_TEST(test_missing_or_stale_sensor_audio_and_network_status_is_fault);
    RUN_TEST(test_normal_outputs_show_system_ready_without_cry_claim);
    RUN_TEST(test_alert_acknowledgement_silences_only_current_alert_and_keeps_red);
    RUN_TEST(test_mute_silences_alert_without_hiding_visual_state);
    RUN_TEST(test_new_alert_resets_acknowledgement_but_same_id_does_not);
    RUN_TEST(test_fault_overrides_alert_and_self_test_outputs);
    RUN_TEST(test_self_test_is_bounded_and_does_not_change_normal_state);
    RUN_TEST(test_self_test_does_not_start_during_active_alert);
    RUN_TEST(test_wav_profile_uses_long_right_press_and_keeps_short_self_test);
    RUN_TEST(test_disabled_inference_cannot_authorize_cry_alert);
    return UNITY_END();
}
