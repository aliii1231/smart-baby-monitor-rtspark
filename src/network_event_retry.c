#include "network_event_retry.h"

#include <stddef.h>
#include <string.h>

#define NETWORK_EVENT_RETRY_LIMIT 3U
#define NETWORK_EVENT_RETRY_COOLDOWN_MS 30000U

void NetworkEventRetry_Init(NetworkEventRetry *retry)
{
    if (retry != NULL) memset(retry, 0, sizeof(*retry));
}

uint32_t NetworkEventRetry_NextDelayMs(NetworkEventRetry *retry)
{
    uint32_t delay;
    if (retry == NULL) return NETWORK_EVENT_RETRY_COOLDOWN_MS;
    if (retry->failures_in_burst >= NETWORK_EVENT_RETRY_LIMIT)
    {
        retry->failures_in_burst = 0U;
        return NETWORK_EVENT_RETRY_COOLDOWN_MS;
    }
    delay = 1000U << retry->failures_in_burst;
    ++retry->failures_in_burst;
    return delay;
}

void NetworkEventRetry_Reset(NetworkEventRetry *retry)
{
    if (retry != NULL) retry->failures_in_burst = 0U;
}
