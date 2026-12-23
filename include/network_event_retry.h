#ifndef NETWORK_EVENT_RETRY_H
#define NETWORK_EVENT_RETRY_H

#include <stdint.h>

typedef struct
{
    uint8_t failures_in_burst;
} NetworkEventRetry;

void NetworkEventRetry_Init(NetworkEventRetry *retry);
uint32_t NetworkEventRetry_NextDelayMs(NetworkEventRetry *retry);
void NetworkEventRetry_Reset(NetworkEventRetry *retry);

#endif
