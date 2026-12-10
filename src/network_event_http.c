#include "network_event_http.h"

#include <stdio.h>
#include <string.h>

#define NETWORK_EVENT_HTTP_REQUEST_MAX 320U
#define NETWORK_EVENT_HTTP_BODY_MAX 96U

static uint8_t valid_ipv4_text(const char *text)
{
    uint8_t dots = 0U;
    uint8_t digits = 0U;
    uint16_t octet = 0U;
    if (text == NULL || *text == '\0') return 0U;
    for (size_t i = 0U; text[i] != '\0'; ++i)
    {
        if (text[i] >= '0' && text[i] <= '9')
        {
            if (++digits > 3U) return 0U;
            octet = (uint16_t)(octet * 10U + (uint16_t)(text[i] - '0'));
            if (octet > 255U) return 0U;
        }
        else if (text[i] == '.')
        {
            if (digits == 0U || dots >= 3U) return 0U;
            ++dots;
            digits = 0U;
            octet = 0U;
        }
        else return 0U;
    }
    return (uint8_t)(dots == 3U && digits != 0U && strlen(text) <= 15U);
}

static uint8_t valid_path(const char *path)
{
    if (path == NULL || path[0] != '/') return 0U;
    size_t length = strlen(path);
    if (length == 0U || length > 48U) return 0U;
    for (size_t i = 0U; i < length; ++i)
    {
        const unsigned char c = (unsigned char)path[i];
        if (c < 0x21U || c > 0x7EU) return 0U;
    }
    return 1U;
}

uint8_t NetworkEventHttp_FormatRequest(const char *server_ipv4,
                                       uint16_t server_port,
                                       const char *path,
                                       const AppEvent *event,
                                       char *output,
                                       size_t output_capacity,
                                       size_t *output_length)
{
    char body[NETWORK_EVENT_HTTP_BODY_MAX];
    int body_length;
    int written;
    if (output_length != NULL) *output_length = 0U;
    if (!valid_ipv4_text(server_ipv4) || server_port == 0U ||
        !valid_path(path) || event == NULL || output == NULL ||
        output_capacity == 0U || output_capacity > NETWORK_EVENT_HTTP_REQUEST_MAX)
        return 0U;

    body_length = snprintf(body, sizeof(body),
                           "{\"sequence\":%lu,\"timestamp_ticks\":%lu,\"type\":%u,\"value\":%ld}",
                           (unsigned long)event->sequence,
                           (unsigned long)event->timestamp_ticks,
                           (unsigned)event->type, (long)event->value);
    if (body_length <= 0 || (size_t)body_length >= sizeof(body))
        return 0U;

    written = snprintf(output, output_capacity,
                       "POST %s HTTP/1.1\r\n"
                       "Host: %s:%u\r\n"
                       "Content-Type: application/json\r\n"
                       "Content-Length: %u\r\n"
                       "Connection: close\r\n\r\n"
                       "%s",
                       path, server_ipv4, (unsigned)server_port,
                       (unsigned)body_length, body);
    if (written <= 0 || (size_t)written >= output_capacity)
    {
        output[0] = '\0';
        return 0U;
    }
    if (output_length != NULL) *output_length = (size_t)written;
    return 1U;
}

static uint8_t is_token_char(uint8_t c)
{
    return (uint8_t)((c >= '0' && c <= '9') ||
                     (c >= 'A' && c <= 'Z') ||
                     (c >= 'a' && c <= 'z') ||
                     c == '!' || c == '#' || c == '$' || c == '%' ||
                     c == '&' || c == '\'' || c == '*' || c == '+' ||
                     c == '-' || c == '.' || c == '^' || c == '_' ||
                     c == '`' || c == '|' || c == '~');
}

NetworkEventHttpResult NetworkEventHttp_ParseResponse(
    const uint8_t *response, size_t response_length,
    uint16_t *status_code)
{
    size_t line_end = 0U;
    size_t header_end = 0U;
    uint16_t status;
    if (status_code != NULL) *status_code = 0U;
    if (response == NULL || response_length == 0U)
        return NETWORK_EVENT_HTTP_INVALID;
    if (response_length > NETWORK_EVENT_HTTP_RESPONSE_MAX)
        return NETWORK_EVENT_HTTP_INVALID;

    for (size_t i = 0U; i + 1U < response_length; ++i)
    {
        if (response[i] == '\r' && response[i + 1U] == '\n')
        {
            line_end = i;
            break;
        }
    }
    if (line_end == 0U)
        return NETWORK_EVENT_HTTP_INCOMPLETE;
    if (line_end < 13U ||
        (memcmp(response, "HTTP/1.0 ", 9U) != 0 &&
         memcmp(response, "HTTP/1.1 ", 9U) != 0) ||
        response[12] != ' ' ||
        response[9] < '0' || response[9] > '9' ||
        response[10] < '0' || response[10] > '9' ||
        response[11] < '0' || response[11] > '9')
        return NETWORK_EVENT_HTTP_INVALID;
    status = (uint16_t)((response[9] - '0') * 100U +
                        (response[10] - '0') * 10U +
                        (response[11] - '0'));
    if (status_code != NULL) *status_code = status;

    for (size_t i = line_end + 2U; i + 3U < response_length; ++i)
    {
        if (response[i] == '\r' && response[i + 1U] == '\n' &&
            response[i + 2U] == '\r' && response[i + 3U] == '\n')
        {
            header_end = i + 4U;
            break;
        }
    }
    if (header_end == 0U)
        return NETWORK_EVENT_HTTP_INCOMPLETE;

    size_t field_start = line_end + 2U;
    while (field_start + 1U < header_end - 2U)
    {
        size_t field_end = field_start;
        while (field_end + 1U < header_end &&
               !(response[field_end] == '\r' &&
                 response[field_end + 1U] == '\n'))
            ++field_end;
        if (field_end == field_start || field_end + 1U >= header_end)
            break;
        size_t colon = field_start;
        while (colon < field_end && response[colon] != ':')
        {
            if (is_token_char(response[colon]) == 0U)
                return NETWORK_EVENT_HTTP_INVALID;
            ++colon;
        }
        if (colon == field_start || colon == field_end)
            return NETWORK_EVENT_HTTP_INVALID;
        for (size_t i = colon + 1U; i < field_end; ++i)
        {
            if ((response[i] < 0x20U && response[i] != '\t') ||
                response[i] > 0x7EU)
                return NETWORK_EVENT_HTTP_INVALID;
        }
        field_start = field_end + 2U;
    }
    return (uint8_t)(status >= 200U && status < 300U)
               ? NETWORK_EVENT_HTTP_SUCCESS
               : NETWORK_EVENT_HTTP_REJECTED;
}
