#ifndef NETWORK_EVENT_HTTP_H
#define NETWORK_EVENT_HTTP_H

#include "app_event_buffer.h"

#include <stddef.h>
#include <stdint.h>

#define NETWORK_EVENT_HTTP_RESPONSE_MAX 256U

typedef enum
{
    NETWORK_EVENT_HTTP_INCOMPLETE = 0U,
    NETWORK_EVENT_HTTP_SUCCESS,
    NETWORK_EVENT_HTTP_REJECTED,
    NETWORK_EVENT_HTTP_INVALID
} NetworkEventHttpResult;

uint8_t NetworkEventHttp_FormatRequest(const char *server_ipv4,
                                       uint16_t server_port,
                                       const char *path,
                                       const AppEvent *event,
                                       char *output,
                                       size_t output_capacity,
                                       size_t *output_length);
NetworkEventHttpResult NetworkEventHttp_ParseResponse(
    const uint8_t *response, size_t response_length,
    uint16_t *status_code);

#endif
