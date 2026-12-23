#ifndef LOCAL_CONTROLS_H
#define LOCAL_CONTROLS_H

#include "display_status.h"

#include <stdint.h>

#define LOCAL_CONTROLS_POLL_MS 10U
#define LOCAL_CONTROLS_DEBOUNCE_MS 30U
#define LOCAL_CONTROLS_WAV_HOLD_MS 1000U

#define LOCAL_BUTTON_UP_MASK    (1U << 0)
#define LOCAL_BUTTON_DOWN_MASK  (1U << 1)
#define LOCAL_BUTTON_LEFT_MASK  (1U << 2)
#define LOCAL_BUTTON_RIGHT_MASK (1U << 3)
#define LOCAL_BUTTON_ALL_MASK   (LOCAL_BUTTON_UP_MASK | \
                                 LOCAL_BUTTON_DOWN_MASK | \
                                 LOCAL_BUTTON_LEFT_MASK | \
                                 LOCAL_BUTTON_RIGHT_MASK)

#define LOCAL_ACTION_ACKNOWLEDGE (1U << 0)
#define LOCAL_ACTION_TOGGLE_MUTE (1U << 1)
#define LOCAL_ACTION_SELF_TEST   (1U << 2)
#define LOCAL_ACTION_WAV_CAPTURE (1U << 3)

typedef enum
{
    LOCAL_FAULT_AHT21 = (1U << 0),
    LOCAL_FAULT_AP3216C = (1U << 1),
    LOCAL_FAULT_ICM20608 = (1U << 2),
    LOCAL_FAULT_AUDIO = (1U << 3),
    LOCAL_FAULT_NETWORK = (1U << 4)
} LocalControlFault;

typedef struct
{
    uint32_t candidate_since_ms;
    uint32_t pressed_since_ms;
    uint8_t candidate_pressed;
    uint8_t stable_pressed;
    uint8_t armed;
    uint8_t long_action_sent;
} LocalControlButton;

typedef struct
{
    LocalControlState state;
    uint32_t fault_mask;
    uint32_t active_alert_id;
    uint32_t acknowledged_alert_id;
    uint32_t alert_cycle_started_ms;
    uint32_t self_test_started_ms;
    LocalControlButton buttons[4];
    uint8_t muted;
    uint8_t self_test_active;
} LocalControls;

typedef struct
{
    LocalControlState state;
    uint32_t fault_mask;
    uint32_t active_alert_id;
    uint8_t alert_acknowledged;
    uint8_t muted;
    uint8_t self_test_active;
    uint8_t red_on;
    uint8_t blue_on;
    uint8_t buzzer_on;
} LocalControlsSnapshot;

/* Input bit set means the corresponding active-low button is electrically low. */
uint8_t LocalControls_DecodeActiveLow(uint8_t pin_high_mask);
void LocalControls_Init(LocalControls *controls, uint8_t initially_pressed,
                        uint32_t now_ms);
uint8_t LocalControls_PollButtons(LocalControls *controls,
                                  uint8_t pressed_mask, uint32_t now_ms,
                                  uint8_t right_button_is_wav_capture);
void LocalControls_ApplyActions(LocalControls *controls, uint8_t actions,
                                uint32_t now_ms);
void LocalControls_SetValidatedAlert(LocalControls *controls,
                                     uint32_t alert_event_id,
                                     uint32_t now_ms);
void LocalControls_ClearAlert(LocalControls *controls);
uint32_t LocalControls_HealthFaults(const DisplayStatus *status,
                                    uint32_t now_ms);
void LocalControls_Update(LocalControls *controls, uint32_t fault_mask,
                          uint32_t now_ms, LocalControlsSnapshot *snapshot);

#endif /* LOCAL_CONTROLS_H */
