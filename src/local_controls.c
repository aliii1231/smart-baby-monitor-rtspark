#include "local_controls.h"

#include <stddef.h>
#include <string.h>

#define LOCAL_ALERT_PERIOD_MS 1000U
#define LOCAL_ALERT_ON_MS      160U
#define LOCAL_FAULT_PHASE_MS   250U
#define LOCAL_SELF_TEST_MS     400U
#define LOCAL_SELF_TEST_STEP_MS 100U

static uint8_t IsStale(uint32_t now_ms, uint32_t timestamp_ms,
                       uint32_t maximum_age_ms)
{
    return (uint8_t)((uint32_t)(now_ms - timestamp_ms) >= maximum_age_ms);
}

uint8_t LocalControls_DecodeActiveLow(uint8_t pin_high_mask)
{
    return (uint8_t)((~pin_high_mask) & LOCAL_BUTTON_ALL_MASK);
}

void LocalControls_Init(LocalControls *controls, uint8_t initially_pressed,
                        uint32_t now_ms)
{
    if (controls == NULL)
        return;
    memset(controls, 0, sizeof(*controls));
    controls->state = LOCAL_STATE_FAULT;
    controls->fault_mask = LOCAL_FAULT_AHT21 | LOCAL_FAULT_AP3216C |
                           LOCAL_FAULT_ICM20608 | LOCAL_FAULT_AUDIO |
                           LOCAL_FAULT_NETWORK;
    for (uint8_t index = 0U; index < 4U; ++index)
    {
        const uint8_t bit = (uint8_t)(1U << index);
        LocalControlButton *button = &controls->buttons[index];
        button->candidate_pressed = (initially_pressed & bit) != 0U;
        button->stable_pressed = button->candidate_pressed;
        button->candidate_since_ms = now_ms;
        button->pressed_since_ms = now_ms;
        /* A held-at-boot button must be released before it can arm. */
        button->armed = (uint8_t)(button->stable_pressed == 0U);
        button->long_action_sent = button->stable_pressed;
    }
}

static uint8_t ButtonIndexMask(uint8_t index)
{
    return (uint8_t)(1U << index);
}

uint8_t LocalControls_PollButtons(LocalControls *controls,
                                  uint8_t pressed_mask, uint32_t now_ms,
                                  uint8_t right_button_is_wav_capture)
{
    if (controls == NULL)
        return 0U;
    uint8_t actions = 0U;
    pressed_mask &= LOCAL_BUTTON_ALL_MASK;
    for (uint8_t index = 0U; index < 4U; ++index)
    {
        LocalControlButton *button = &controls->buttons[index];
        const uint8_t raw_pressed =
            (uint8_t)((pressed_mask & ButtonIndexMask(index)) != 0U);
        if (raw_pressed != button->candidate_pressed)
        {
            button->candidate_pressed = raw_pressed;
            button->candidate_since_ms = now_ms;
        }
        if (button->candidate_pressed != button->stable_pressed &&
            (uint32_t)(now_ms - button->candidate_since_ms) >=
                LOCAL_CONTROLS_DEBOUNCE_MS)
        {
            button->stable_pressed = button->candidate_pressed;
            if (button->stable_pressed != 0U)
            {
                if (button->armed != 0U)
                {
                    button->armed = 0U;
                    button->pressed_since_ms = now_ms;
                    button->long_action_sent = 0U;
                    if (index == 2U)
                        actions |= LOCAL_ACTION_ACKNOWLEDGE;
                    else if (index == 1U)
                        actions |= LOCAL_ACTION_TOGGLE_MUTE;
                    else if (index == 3U &&
                             right_button_is_wav_capture == 0U)
                        actions |= LOCAL_ACTION_SELF_TEST;
                }
            }
            else
            {
                if (index == 3U && right_button_is_wav_capture != 0U &&
                    button->armed == 0U &&
                    button->long_action_sent == 0U)
                    actions |= LOCAL_ACTION_SELF_TEST;
                button->armed = 1U;
                button->long_action_sent = 0U;
            }
        }
        if (index == 3U && right_button_is_wav_capture != 0U &&
            button->stable_pressed != 0U && button->armed == 0U &&
            button->long_action_sent == 0U &&
            (uint32_t)(now_ms - button->pressed_since_ms) >=
                LOCAL_CONTROLS_WAV_HOLD_MS)
        {
            button->long_action_sent = 1U;
            actions |= LOCAL_ACTION_WAV_CAPTURE;
        }
    }
    return actions;
}

void LocalControls_ApplyActions(LocalControls *controls, uint8_t actions,
                                uint32_t now_ms)
{
    if (controls == NULL)
        return;
    if ((actions & LOCAL_ACTION_ACKNOWLEDGE) != 0U &&
        controls->active_alert_id != 0U)
        controls->acknowledged_alert_id = controls->active_alert_id;
    if ((actions & LOCAL_ACTION_TOGGLE_MUTE) != 0U)
        controls->muted = (uint8_t)(controls->muted == 0U);
    if ((actions & LOCAL_ACTION_SELF_TEST) != 0U &&
        controls->state == LOCAL_STATE_NORMAL && controls->fault_mask == 0U &&
        controls->active_alert_id == 0U)
    {
        controls->self_test_active = 1U;
        controls->self_test_started_ms = now_ms;
    }
}

void LocalControls_SetValidatedAlert(LocalControls *controls,
                                     uint32_t alert_event_id,
                                     uint32_t now_ms)
{
    if (controls == NULL || alert_event_id == 0U ||
        alert_event_id == controls->active_alert_id)
        return;
    controls->active_alert_id = alert_event_id;
    controls->acknowledged_alert_id = 0U;
    controls->alert_cycle_started_ms = now_ms;
    controls->self_test_active = 0U;
}

void LocalControls_ClearAlert(LocalControls *controls)
{
    if (controls == NULL)
        return;
    controls->active_alert_id = 0U;
    controls->acknowledged_alert_id = 0U;
}

uint32_t LocalControls_HealthFaults(const DisplayStatus *status,
                                    uint32_t now_ms)
{
    if (status == NULL)
        return LOCAL_FAULT_AHT21 | LOCAL_FAULT_AP3216C |
               LOCAL_FAULT_ICM20608 | LOCAL_FAULT_AUDIO |
               LOCAL_FAULT_NETWORK;

    uint32_t faults = 0U;
    if (status->environment_state != DISPLAY_READING_VALID ||
        IsStale(now_ms, status->environment_timestamp_ms,
                DISPLAY_ENVIRONMENT_STALE_MS) != 0U)
        faults |= LOCAL_FAULT_AHT21;
    if (status->light_state != DISPLAY_READING_VALID ||
        IsStale(now_ms, status->light_timestamp_ms,
                DISPLAY_LIGHT_STALE_MS) != 0U)
        faults |= LOCAL_FAULT_AP3216C;
    if (status->motion_state != DISPLAY_READING_VALID ||
        IsStale(now_ms, status->motion_timestamp_ms,
                DISPLAY_MOTION_STALE_MS) != 0U)
        faults |= LOCAL_FAULT_ICM20608;
    if (status->monitor_state != DISPLAY_MONITOR_READY ||
        IsStale(now_ms, status->monitor_timestamp_ms,
                DISPLAY_MONITOR_STALE_MS) != 0U)
        faults |= LOCAL_FAULT_AUDIO;
    if (status->wifi_state != DISPLAY_WIFI_CONNECTED ||
        status->network_state != DISPLAY_NETWORK_READY ||
        IsStale(now_ms, status->network_timestamp_ms,
                DISPLAY_NETWORK_STALE_MS) != 0U)
        faults |= LOCAL_FAULT_NETWORK;
    return faults;
}

static void FillSnapshot(const LocalControls *controls,
                         LocalControlsSnapshot *snapshot)
{
    snapshot->state = controls->state;
    snapshot->fault_mask = controls->fault_mask;
    snapshot->active_alert_id = controls->active_alert_id;
    snapshot->alert_acknowledged = (uint8_t)(
        controls->active_alert_id != 0U &&
        controls->acknowledged_alert_id == controls->active_alert_id);
    snapshot->muted = controls->muted;
    snapshot->self_test_active = controls->self_test_active;
    snapshot->red_on = 0U;
    snapshot->blue_on = 0U;
    snapshot->buzzer_on = 0U;
}

void LocalControls_Update(LocalControls *controls, uint32_t fault_mask,
                          uint32_t now_ms, LocalControlsSnapshot *snapshot)
{
    if (controls == NULL || snapshot == NULL)
        return;
    const LocalControlState previous_state = controls->state;
    controls->fault_mask = fault_mask;
    if (fault_mask != 0U)
        controls->state = LOCAL_STATE_FAULT;
    else if (controls->active_alert_id != 0U)
        controls->state = LOCAL_STATE_ALERT;
    else
        controls->state = LOCAL_STATE_NORMAL;

    if (controls->state != LOCAL_STATE_NORMAL)
        controls->self_test_active = 0U;
    if (controls->state == LOCAL_STATE_ALERT &&
        previous_state != LOCAL_STATE_ALERT)
        controls->alert_cycle_started_ms = now_ms;
    if (controls->self_test_active != 0U &&
        (uint32_t)(now_ms - controls->self_test_started_ms) >=
            LOCAL_SELF_TEST_MS)
        controls->self_test_active = 0U;

    FillSnapshot(controls, snapshot);
    if (controls->state == LOCAL_STATE_ALERT)
    {
        snapshot->red_on = 1U;
        const uint8_t acknowledged = (uint8_t)(
            controls->acknowledged_alert_id == controls->active_alert_id);
        if (controls->muted == 0U && acknowledged == 0U &&
            (uint32_t)(now_ms - controls->alert_cycle_started_ms) %
                LOCAL_ALERT_PERIOD_MS < LOCAL_ALERT_ON_MS)
            snapshot->buzzer_on = 1U;
        return;
    }
    if (controls->state == LOCAL_STATE_FAULT)
    {
        const uint8_t phase = (uint8_t)(
            ((uint32_t)(now_ms / LOCAL_FAULT_PHASE_MS)) & 1U);
        snapshot->red_on = (uint8_t)(phase == 0U);
        snapshot->blue_on = (uint8_t)(phase != 0U);
        return;
    }

    if (controls->self_test_active != 0U)
    {
        const uint32_t elapsed =
            (uint32_t)(now_ms - controls->self_test_started_ms);
        const uint32_t phase = elapsed / LOCAL_SELF_TEST_STEP_MS;
        if (phase == 0U)
            snapshot->red_on = 1U;
        else if (phase == 1U)
            snapshot->blue_on = 1U;
        else if (phase == 2U && controls->muted == 0U)
            snapshot->buzzer_on = 1U;
        return;
    }
    snapshot->blue_on = 1U;
}
