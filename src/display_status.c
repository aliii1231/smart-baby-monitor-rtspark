#include "display_status.h"

#define AHT_TEMPERATURE_MIN_X100 (-4000)
#define AHT_TEMPERATURE_MAX_X100 8500
#define AHT_HUMIDITY_MAX_X100 10000U
#define AP3216C_LUX_MAX_X100 2359260U

static void AppendChar(char *line, uint8_t *length, char value)
{
    if (*length < DISPLAY_STATUS_LINE_CAPACITY - 1U)
    {
        line[*length] = value;
        ++(*length);
        line[*length] = '\0';
    }
}

static void AppendText(char *line, uint8_t *length, const char *value)
{
    if (value == 0)
        return;
    while (*value != '\0')
    {
        AppendChar(line, length, *value);
        ++value;
    }
}

static void AppendUnsigned(char *line, uint8_t *length, uint32_t value)
{
    char digits[10];
    uint8_t count = 0U;
    do
    {
        digits[count++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U && count < sizeof(digits));
    while (count != 0U)
        AppendChar(line, length, digits[--count]);
}

static void AppendFixed2(char *line, uint8_t *length, int32_t value_x100)
{
    uint32_t magnitude;
    if (value_x100 < 0)
    {
        AppendChar(line, length, '-');
        magnitude = (uint32_t)(-value_x100);
    }
    else
    {
        magnitude = (uint32_t)value_x100;
    }
    AppendUnsigned(line, length, magnitude / 100U);
    AppendChar(line, length, '.');
    AppendChar(line, length, (char)('0' + ((magnitude / 10U) % 10U)));
    AppendChar(line, length, (char)('0' + (magnitude % 10U)));
}

static void SetLine(char *line, const char *text)
{
    uint8_t length = 0U;
    line[0] = '\0';
    AppendText(line, &length, text);
}

static uint8_t IsStale(uint32_t now_ms, uint32_t timestamp_ms,
                       uint32_t maximum_age_ms)
{
    return (uint8_t)((uint32_t)(now_ms - timestamp_ms) >= maximum_age_ms);
}

void DisplayStatus_Init(DisplayStatus *status)
{
    if (status == 0)
        return;
    status->temperature_x100 = 0;
    status->humidity_x100 = 0U;
    status->environment_timestamp_ms = 0U;
    status->environment_state = DISPLAY_READING_UNKNOWN;
    status->lux_x100 = 0U;
    status->light_timestamp_ms = 0U;
    status->light_state = DISPLAY_READING_UNKNOWN;
    status->motion_timestamp_ms = 0U;
    status->motion_state = DISPLAY_READING_UNKNOWN;
    status->monitor_timestamp_ms = 0U;
    status->monitor_state = DISPLAY_MONITOR_UNKNOWN;
    status->wifi_state = DISPLAY_WIFI_UNKNOWN;
    status->network_timestamp_ms = 0U;
    status->network_state = DISPLAY_NETWORK_UNKNOWN;
    status->local_state = LOCAL_STATE_FAULT;
    status->local_fault_mask = 0U;
    status->active_alert_id = 0U;
    status->alert_acknowledged = 0U;
    status->audio_muted = 0U;
    status->self_test_active = 0U;
}

void DisplayStatus_SetEnvironment(DisplayStatus *status, int valid,
                                  int32_t temperature_x100,
                                  uint16_t humidity_x100,
                                  uint32_t timestamp_ms)
{
    if (status == 0)
        return;
    status->environment_timestamp_ms = timestamp_ms;
    if (valid == 0 || temperature_x100 < AHT_TEMPERATURE_MIN_X100 ||
        temperature_x100 > AHT_TEMPERATURE_MAX_X100 ||
        humidity_x100 > AHT_HUMIDITY_MAX_X100)
    {
        status->environment_state = DISPLAY_READING_FAULT;
        return;
    }
    status->temperature_x100 = temperature_x100;
    status->humidity_x100 = humidity_x100;
    status->environment_state = DISPLAY_READING_VALID;
}

void DisplayStatus_SetLight(DisplayStatus *status, int valid,
                            uint32_t lux_x100, uint32_t timestamp_ms)
{
    if (status == 0)
        return;
    status->light_timestamp_ms = timestamp_ms;
    if (valid == 0 || lux_x100 > AP3216C_LUX_MAX_X100)
    {
        status->light_state = DISPLAY_READING_FAULT;
        return;
    }
    status->lux_x100 = lux_x100;
    status->light_state = DISPLAY_READING_VALID;
}

void DisplayStatus_SetMotion(DisplayStatus *status, int valid,
                             uint32_t timestamp_ms)
{
    if (status == 0)
        return;
    status->motion_timestamp_ms = timestamp_ms;
    status->motion_state = valid != 0
        ? DISPLAY_READING_VALID : DISPLAY_READING_FAULT;
}

void DisplayStatus_SetMonitor(DisplayStatus *status,
                              DisplayMonitorState state,
                              uint32_t timestamp_ms)
{
    if (status == 0)
        return;
    if (state < DISPLAY_MONITOR_STARTING || state > DISPLAY_MONITOR_FAULT)
        state = DISPLAY_MONITOR_UNKNOWN;
    status->monitor_state = state;
    status->monitor_timestamp_ms = timestamp_ms;
}

void DisplayStatus_SetWifi(DisplayStatus *status, DisplayWifiState state)
{
    if (status == 0)
        return;
    if (state > DISPLAY_WIFI_FAULT)
        state = DISPLAY_WIFI_UNKNOWN;
    status->wifi_state = state;
}

void DisplayStatus_SetNetwork(DisplayStatus *status, DisplayNetworkState state,
                              uint32_t timestamp_ms)
{
    if (status == 0)
        return;
    if (state > DISPLAY_NETWORK_FAULT)
        state = DISPLAY_NETWORK_UNKNOWN;
    status->network_state = state;
    status->network_timestamp_ms = timestamp_ms;
}

void DisplayStatus_SetLocalControls(DisplayStatus *status,
                                    LocalControlState state,
                                    uint32_t fault_mask,
                                    uint32_t alert_event_id,
                                    uint8_t alert_acknowledged,
                                    uint8_t audio_muted,
                                    uint8_t self_test_active)
{
    if (status == 0)
        return;
    if (state > LOCAL_STATE_FAULT)
        state = LOCAL_STATE_FAULT;
    status->local_state = state;
    status->local_fault_mask = fault_mask;
    status->active_alert_id = alert_event_id;
    status->alert_acknowledged = alert_acknowledged != 0U ? 1U : 0U;
    status->audio_muted = audio_muted != 0U ? 1U : 0U;
    status->self_test_active = self_test_active != 0U ? 1U : 0U;
}

static void FormatEnvironment(const DisplayStatus *status, uint32_t now_ms,
                              char *temperature, char *humidity)
{
    uint8_t temp_length = 0U;
    uint8_t humidity_length = 0U;
    SetLine(temperature, "TEMP: ");
    SetLine(humidity, "HUMIDITY: ");
    temp_length = 6U;
    humidity_length = 10U;

    if (status->environment_state == DISPLAY_READING_FAULT)
    {
        AppendText(temperature, &temp_length, "FAULT");
        AppendText(humidity, &humidity_length, "FAULT");
    }
    else if (status->environment_state != DISPLAY_READING_VALID)
    {
        AppendText(temperature, &temp_length, "-- C");
        AppendText(humidity, &humidity_length, "-- %");
    }
    else if (IsStale(now_ms, status->environment_timestamp_ms,
                     DISPLAY_ENVIRONMENT_STALE_MS) != 0U)
    {
        AppendText(temperature, &temp_length, "STALE");
        AppendText(humidity, &humidity_length, "STALE");
    }
    else
    {
        AppendFixed2(temperature, &temp_length,
                     status->temperature_x100);
        AppendText(temperature, &temp_length, " C");
        AppendUnsigned(humidity, &humidity_length,
                       (uint32_t)(status->humidity_x100 / 100U));
        AppendChar(humidity, &humidity_length, '.');
        AppendChar(humidity, &humidity_length,
                   (char)('0' + ((status->humidity_x100 / 10U) % 10U)));
        AppendChar(humidity, &humidity_length,
                   (char)('0' + (status->humidity_x100 % 10U)));
        AppendText(humidity, &humidity_length, " %");
    }
}

static void FormatLight(const DisplayStatus *status, uint32_t now_ms,
                       char *line)
{
    uint8_t length = 0U;
    SetLine(line, "AMBIENT: ");
    length = 9U;
    if (status->light_state == DISPLAY_READING_FAULT)
        AppendText(line, &length, "FAULT");
    else if (status->light_state != DISPLAY_READING_VALID)
        AppendText(line, &length, "-- LX");
    else if (IsStale(now_ms, status->light_timestamp_ms,
                     DISPLAY_LIGHT_STALE_MS) != 0U)
        AppendText(line, &length, "STALE");
    else
    {
        AppendUnsigned(line, &length, status->lux_x100 / 100U);
        AppendText(line, &length, " LX");
    }
}

static const char *WifiText(DisplayWifiState state)
{
    switch (state)
    {
    case DISPLAY_WIFI_IDENTIFIED: return "IDENTIFIED";
    case DISPLAY_WIFI_STATION: return "STATION";
    case DISPLAY_WIFI_CONNECTING: return "CONNECTING";
    case DISPLAY_WIFI_CONNECTED: return "CONNECTED";
    case DISPLAY_WIFI_DISCONNECTED: return "DISCONNECTED";
    case DISPLAY_WIFI_FAULT: return "FAULT";
    case DISPLAY_WIFI_UNKNOWN:
    default: return "UNKNOWN";
    }
}

static const char *NetworkText(const DisplayStatus *status, uint32_t now_ms)
{
    if (status->network_state == DISPLAY_NETWORK_UNKNOWN ||
        status->network_state == DISPLAY_NETWORK_ASSOCIATING ||
        status->network_state == DISPLAY_NETWORK_DHCP)
        return "NET:WAIT";
    if (IsStale(now_ms, status->network_timestamp_ms,
                DISPLAY_NETWORK_STALE_MS) != 0U)
        return "NET:STALE";
    switch (status->network_state)
    {
    case DISPLAY_NETWORK_READY: return "NET:BOUND";
    case DISPLAY_NETWORK_DISCONNECTED: return "NET:DOWN";
    case DISPLAY_NETWORK_FAULT: return "NET:FAULT";
    case DISPLAY_NETWORK_UNKNOWN:
    case DISPLAY_NETWORK_ASSOCIATING:
    case DISPLAY_NETWORK_DHCP:
    default: return "NET:WAIT";
    }
}

static const char *AudioText(const DisplayStatus *status, uint32_t now_ms)
{
    if (status->monitor_state == DISPLAY_MONITOR_UNKNOWN ||
        status->monitor_state == DISPLAY_MONITOR_STARTING)
        return "AUD:WAIT";
    if (IsStale(now_ms, status->monitor_timestamp_ms,
                DISPLAY_MONITOR_STALE_MS) != 0U)
        return "AUD:STALE";
    switch (status->monitor_state)
    {
    case DISPLAY_MONITOR_READY: return "AUD:READY";
    case DISPLAY_MONITOR_WARNING: return "AUD:WARN";
    case DISPLAY_MONITOR_FAULT: return "AUD:FAULT";
    case DISPLAY_MONITOR_STARTING:
    case DISPLAY_MONITOR_UNKNOWN:
    default: return "MONITOR: STARTING";
    }
}

static const char *LocalStateText(const DisplayStatus *status)
{
    if (status->self_test_active != 0U)
        return "SYS:NORMAL TEST";
    if (status->local_state == LOCAL_STATE_ALERT)
        return status->alert_acknowledged != 0U
            ? "SYS:ALERT ACK" : "SYS:ALERT";
    if (status->local_state == LOCAL_STATE_NORMAL)
        return status->audio_muted != 0U
            ? "SYS:NORMAL MUTE:ON" : "SYS:NORMAL MUTE:OFF";
    return status->audio_muted != 0U
        ? "SYS:FAULT MUTE:ON" : "SYS:FAULT";
}

void DisplayStatus_Format(const DisplayStatus *status, uint32_t now_ms,
                          char lines[DISPLAY_STATUS_ROW_COUNT]
                                      [DISPLAY_STATUS_LINE_CAPACITY])
{
    if (lines == 0)
        return;
    for (uint8_t row = 0U; row < DISPLAY_STATUS_ROW_COUNT; ++row)
        lines[row][0] = '\0';
    if (status == 0)
        return;

    SetLine(lines[0], "SMART BABY MONITOR");
    FormatEnvironment(status, now_ms, lines[1], lines[2]);
    FormatLight(status, now_ms, lines[3]);
    uint8_t wifi_length = 6U;
    SetLine(lines[4], "WIFI: ");
    AppendText(lines[4], &wifi_length, WifiText(status->wifi_state));
    uint8_t network_length = 0U;
    SetLine(lines[5], "");
    AppendText(lines[5], &network_length, NetworkText(status, now_ms));
    AppendChar(lines[5], &network_length, ' ');
    AppendText(lines[5], &network_length, AudioText(status, now_ms));
    SetLine(lines[6], LocalStateText(status));
    SetLine(lines[7], "CRY:UNAVAILABLE");
}
