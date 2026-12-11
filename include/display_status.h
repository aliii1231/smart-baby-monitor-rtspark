#ifndef DISPLAY_STATUS_H
#define DISPLAY_STATUS_H

#include <stdint.h>

#define DISPLAY_STATUS_ROW_COUNT 8U
#define DISPLAY_STATUS_LINE_CAPACITY 21U

#define DISPLAY_ENVIRONMENT_STALE_MS 6000U
#define DISPLAY_LIGHT_STALE_MS 3000U
#define DISPLAY_MOTION_STALE_MS 3000U
#define DISPLAY_MONITOR_STALE_MS 3000U
#define DISPLAY_NETWORK_STALE_MS 5000U

typedef enum
{
    DISPLAY_READING_UNKNOWN = 0,
    DISPLAY_READING_VALID,
    DISPLAY_READING_FAULT
} DisplayReadingState;

typedef enum
{
    DISPLAY_WIFI_UNKNOWN = 0,
    DISPLAY_WIFI_IDENTIFIED,
    DISPLAY_WIFI_STATION,
    DISPLAY_WIFI_CONNECTING,
    DISPLAY_WIFI_CONNECTED,
    DISPLAY_WIFI_DISCONNECTED,
    DISPLAY_WIFI_FAULT
} DisplayWifiState;

typedef enum
{
    DISPLAY_NETWORK_UNKNOWN = 0,
    DISPLAY_NETWORK_ASSOCIATING,
    DISPLAY_NETWORK_DHCP,
    DISPLAY_NETWORK_READY,
    DISPLAY_NETWORK_DISCONNECTED,
    DISPLAY_NETWORK_FAULT
} DisplayNetworkState;

typedef enum
{
    DISPLAY_MONITOR_UNKNOWN = 0,
    DISPLAY_MONITOR_STARTING,
    DISPLAY_MONITOR_READY,
    DISPLAY_MONITOR_WARNING,
    DISPLAY_MONITOR_FAULT
} DisplayMonitorState;

typedef enum
{
    LOCAL_STATE_NORMAL = 0,
    LOCAL_STATE_ALERT,
    LOCAL_STATE_FAULT
} LocalControlState;

typedef struct
{
    int32_t temperature_x100;
    uint16_t humidity_x100;
    uint32_t environment_timestamp_ms;
    DisplayReadingState environment_state;

    uint32_t lux_x100;
    uint32_t light_timestamp_ms;
    DisplayReadingState light_state;

    uint32_t motion_timestamp_ms;
    DisplayReadingState motion_state;

    uint32_t monitor_timestamp_ms;
    DisplayMonitorState monitor_state;
    DisplayWifiState wifi_state;
    uint32_t network_timestamp_ms;
    DisplayNetworkState network_state;

    LocalControlState local_state;
    uint32_t local_fault_mask;
    uint32_t active_alert_id;
    uint8_t alert_acknowledged;
    uint8_t audio_muted;
    uint8_t self_test_active;
} DisplayStatus;

void DisplayStatus_Init(DisplayStatus *status);
void DisplayStatus_SetEnvironment(DisplayStatus *status, int valid,
                                  int32_t temperature_x100,
                                  uint16_t humidity_x100,
                                  uint32_t timestamp_ms);
void DisplayStatus_SetLight(DisplayStatus *status, int valid,
                            uint32_t lux_x100, uint32_t timestamp_ms);
void DisplayStatus_SetMotion(DisplayStatus *status, int valid,
                             uint32_t timestamp_ms);
void DisplayStatus_SetMonitor(DisplayStatus *status,
                              DisplayMonitorState state,
                              uint32_t timestamp_ms);
void DisplayStatus_SetWifi(DisplayStatus *status, DisplayWifiState state);
void DisplayStatus_SetNetwork(DisplayStatus *status, DisplayNetworkState state,
                              uint32_t timestamp_ms);
void DisplayStatus_SetLocalControls(DisplayStatus *status,
                                    LocalControlState state,
                                    uint32_t fault_mask,
                                    uint32_t alert_event_id,
                                    uint8_t alert_acknowledged,
                                    uint8_t audio_muted,
                                    uint8_t self_test_active);
void DisplayStatus_Format(const DisplayStatus *status, uint32_t now_ms,
                          char lines[DISPLAY_STATUS_ROW_COUNT]
                                      [DISPLAY_STATUS_LINE_CAPACITY]);

#endif /* DISPLAY_STATUS_H */
