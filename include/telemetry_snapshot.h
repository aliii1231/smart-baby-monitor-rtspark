#ifndef TELEMETRY_SNAPSHOT_H
#define TELEMETRY_SNAPSHOT_H
#include <stdint.h>
typedef struct {
    int32_t temperature_x100;
    uint32_t humidity_x100, lux_x100, proximity_raw, tilt_cdeg;
    uint32_t environment_ticks, light_ticks, motion_ticks;
    uint8_t environment_status, light_status, motion_status, moving;
    uint8_t environment_seen, light_seen, motion_seen;
    uint8_t wifi_state, network_state, audio_state;
    uint32_t fault_mask;
} TelemetrySnapshot;
#endif
