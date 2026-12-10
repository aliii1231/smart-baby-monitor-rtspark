#include <unity.h>

#include "app_event_buffer.h"
#include "network_event_http.h"
#include "network_event_retry.h"

#include <stdio.h>
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_request_format_has_bounded_json_and_exact_content_length(void)
{
    const AppEvent event = {
        .sequence = 42U,
        .timestamp_ticks = 123456U,
        .type = APP_EVENT_AUDIO_STATE,
        .value = -3
    };
    char request[256];
    char expected_length[32];
    size_t request_length = 0U;
    TEST_ASSERT_EQUAL_UINT8(1U, NetworkEventHttp_FormatRequest(
        "192.168.1.12", 8080U, "/events", &event, request,
        sizeof(request), &request_length));
    const char *body = strstr(request, "\r\n\r\n");
    TEST_ASSERT_NOT_NULL(body);
    body += 4U;
    TEST_ASSERT_EQUAL_UINT32(strlen(request), request_length);
    TEST_ASSERT_NOT_NULL(strstr(request, "POST /events HTTP/1.1\r\n"));
    TEST_ASSERT_NOT_NULL(strstr(request, "Host: 192.168.1.12:8080\r\n"));
    TEST_ASSERT_NOT_NULL(strstr(request,
        "{\"sequence\":42,\"timestamp_ticks\":123456,\"type\":4,\"value\":-3}"));
    TEST_ASSERT_GREATER_THAN_UINT32(0U, strlen(body));
    (void)snprintf(expected_length, sizeof(expected_length),
                   "Content-Length: %lu\r\n", (unsigned long)strlen(body));
    TEST_ASSERT_NOT_NULL(strstr(request, expected_length));
}

void test_request_rejects_invalid_endpoint_and_small_output_buffer(void)
{
    const AppEvent event = {1U, 2U, APP_EVENT_WIFI_STATE, 3};
    char request[256];
    size_t length = 99U;
    TEST_ASSERT_EQUAL_UINT8(0U, NetworkEventHttp_FormatRequest(
        "999.1.1.1", 80U, "/events", &event, request,
        sizeof(request), &length));
    TEST_ASSERT_EQUAL_UINT8(0U, NetworkEventHttp_FormatRequest(
        "192.168.1.2", 80U, "/events\r\nX: bad", &event, request,
        sizeof(request), &length));
    TEST_ASSERT_EQUAL_UINT8(0U, NetworkEventHttp_FormatRequest(
        "192.168.1.2", 80U, "/events", &event, request, 16U, &length));
    TEST_ASSERT_EQUAL_UINT8(0U, NetworkEventHttp_FormatRequest(
        "192.168.1.2", 80U,
        "/012345678901234567890123456789012345678901234567x",
        &event, request, sizeof(request), &length));
    TEST_ASSERT_EQUAL_UINT32(0U, length);
}

void test_response_parser_accepts_only_complete_2xx_headers(void)
{
    static const uint8_t success[] =
        "HTTP/1.1 204 No Content\r\nContent-Length: 0\r\n\r\n";
    static const uint8_t incomplete[] = "HTTP/1.1 204 No Content\r\n";
    static const uint8_t rejected[] =
        "HTTP/1.0 503 Unavailable\r\nContent-Length: 0\r\n\r\n";
    static const uint8_t malformed[] =
        "HTTP/1.1 2XX Success\r\n\r\n";
    uint16_t status;
    TEST_ASSERT_EQUAL(NETWORK_EVENT_HTTP_SUCCESS,
        NetworkEventHttp_ParseResponse(success, sizeof(success) - 1U, &status));
    TEST_ASSERT_EQUAL_UINT16(204U, status);
    TEST_ASSERT_EQUAL(NETWORK_EVENT_HTTP_INCOMPLETE,
        NetworkEventHttp_ParseResponse(incomplete, sizeof(incomplete) - 1U,
                                       &status));
    TEST_ASSERT_EQUAL(NETWORK_EVENT_HTTP_REJECTED,
        NetworkEventHttp_ParseResponse(rejected, sizeof(rejected) - 1U,
                                       &status));
    TEST_ASSERT_EQUAL_UINT16(503U, status);
    TEST_ASSERT_EQUAL(NETWORK_EVENT_HTTP_INVALID,
        NetworkEventHttp_ParseResponse(malformed, sizeof(malformed) - 1U,
                                       &status));
}

void test_response_parser_rejects_input_over_fixed_buffer_limit(void)
{
    uint8_t oversized[NETWORK_EVENT_HTTP_RESPONSE_MAX + 1U] = {0};
    TEST_ASSERT_EQUAL(NETWORK_EVENT_HTTP_INVALID,
        NetworkEventHttp_ParseResponse(oversized, sizeof(oversized), NULL));
}

void test_failure_keeps_event_for_retry_and_success_acknowledges_matching_head(void)
{
    static const uint8_t failure[] =
        "HTTP/1.1 500 Error\r\nContent-Length: 0\r\n\r\n";
    static const uint8_t success[] =
        "HTTP/1.1 202 Accepted\r\nContent-Length: 0\r\n\r\n";
    AppEventBuffer buffer;
    AppEvent event;
    AppEventBuffer_Init(&buffer);
    TEST_ASSERT_EQUAL_UINT8(1U,
        AppEventBuffer_Push(&buffer, APP_EVENT_AP3216C_STATUS, 10U, 1));
    TEST_ASSERT_EQUAL_UINT8(1U, AppEventBuffer_Peek(&buffer, &event));
    if (NetworkEventHttp_ParseResponse(failure, sizeof(failure) - 1U, NULL) ==
        NETWORK_EVENT_HTTP_SUCCESS)
        (void)AppEventBuffer_Acknowledge(&buffer, event.sequence);
    TEST_ASSERT_EQUAL_UINT8(1U, AppEventBuffer_Count(&buffer));
    TEST_ASSERT_EQUAL_UINT8(1U, AppEventBuffer_Peek(&buffer, &event));
    TEST_ASSERT_EQUAL_UINT32(0U, event.sequence);
    TEST_ASSERT_EQUAL(NETWORK_EVENT_HTTP_REJECTED,
        NetworkEventHttp_ParseResponse(failure, sizeof(failure) - 1U, NULL));
    TEST_ASSERT_EQUAL_UINT8(1U, AppEventBuffer_Count(&buffer));
    TEST_ASSERT_EQUAL_UINT8(1U, AppEventBuffer_Peek(&buffer, &event));
    TEST_ASSERT_EQUAL_UINT32(0U, event.sequence);
    TEST_ASSERT_EQUAL_UINT8(1U,
        NetworkEventHttp_ParseResponse(success, sizeof(success) - 1U, NULL) ==
                NETWORK_EVENT_HTTP_SUCCESS
            ? AppEventBuffer_Acknowledge(&buffer, event.sequence) : 0U);
    TEST_ASSERT_EQUAL_UINT8(0U, AppEventBuffer_Count(&buffer));
}

void test_retry_burst_is_bounded_and_recovery_resets_backoff(void)
{
    NetworkEventRetry retry;
    NetworkEventRetry_Init(&retry);
    TEST_ASSERT_EQUAL_UINT32(1000U, NetworkEventRetry_NextDelayMs(&retry));
    TEST_ASSERT_EQUAL_UINT32(2000U, NetworkEventRetry_NextDelayMs(&retry));
    TEST_ASSERT_EQUAL_UINT32(4000U, NetworkEventRetry_NextDelayMs(&retry));
    TEST_ASSERT_EQUAL_UINT32(30000U, NetworkEventRetry_NextDelayMs(&retry));
    NetworkEventRetry_Reset(&retry);
    TEST_ASSERT_EQUAL_UINT32(1000U, NetworkEventRetry_NextDelayMs(&retry));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_request_format_has_bounded_json_and_exact_content_length);
    RUN_TEST(test_request_rejects_invalid_endpoint_and_small_output_buffer);
    RUN_TEST(test_response_parser_accepts_only_complete_2xx_headers);
    RUN_TEST(test_response_parser_rejects_input_over_fixed_buffer_limit);
    RUN_TEST(test_failure_keeps_event_for_retry_and_success_acknowledges_matching_head);
    RUN_TEST(test_retry_burst_is_bounded_and_recovery_resets_backoff);
    return UNITY_END();
}
