#include "clock_config.h"
#include "spi2_bus.h"
#include "stm32f4xx_hal.h"
#include "usart1_log.h"
#include "queue.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static QueueHandle_t logs;
static uint32_t dropped;
static uint32_t trace_lost;
static RwTransport transport;
static uint8_t tx[RW_PACKET_SIZE], rx[RW_PACKET_SIZE];
static IWDG_HandleTypeDef watchdog;
#ifndef RW007_SPI_PRESCALER
#define RW007_SPI_PRESCALER SPI_BAUDRATEPRESCALER_64
#endif
#define LOG_LINE_SIZE 160U
#define LOG_QUEUE_LENGTH 12U
#define TRACE_LOG_WAIT_MS 20U

static void report(const char *format, ...)
{
    char line[LOG_LINE_SIZE] = {0};
    va_list args;
    va_start(args, format);
    (void)vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (xQueueSend(logs, line, 0) != pdPASS) ++dropped;
}
static void compact_header(const uint8_t header[RW_HEADER_SIZE], char out[33])
{
    static const char hex[] = "0123456789ABCDEF";
    for (size_t i = 0; i < RW_HEADER_SIZE; ++i) {
        out[2U * i] = hex[header[i] >> 4];
        out[2U * i + 1U] = hex[header[i] & 0x0FU];
    }
    out[32] = '\0';
}
static void trace_line(const char *line)
{
    if (xQueueSend(logs, line, pdMS_TO_TICKS(TRACE_LOG_WAIT_MS)) != pdPASS) {
        ++dropped;
        ++trace_lost;
    }
}
static void format_diag_field(char out[12], uint8_t present, uint32_t value)
{
    if (present != 0U)
        (void)snprintf(out, 12U, "%lu", (unsigned long)value);
    else
        (void)snprintf(out, 12U, "-");
}
static void report_response_diagnostic(const RwResponseDiagnostics *diag,
                                       RwStatus status, uint16_t submit_seq,
                                       uint16_t response_seq)
{
    if (diag == NULL || diag->length_reason == RW_RESP_LEN_NONE) return;
    char outer[12], type[12], command_id[12], value_length[12], remote[12];
    char line[LOG_LINE_SIZE];
    format_diag_field(outer,
        diag->parsed_fields & RW_RESP_FIELD_OUTER_LENGTH,
        diag->declared_outer_length);
    format_diag_field(type, diag->parsed_fields & RW_RESP_FIELD_TYPE,
                      diag->response_type);
    format_diag_field(command_id, diag->parsed_fields & RW_RESP_FIELD_COMMAND,
                      diag->command_id);
    format_diag_field(value_length,
        diag->parsed_fields & RW_RESP_FIELD_VALUE_LENGTH,
        diag->nested_value_length);
    format_diag_field(remote,
        diag->parsed_fields & RW_RESP_FIELD_REMOTE_RESULT,
        diag->remote_result);
    (void)snprintf(line, sizeof(line),
        "RW007 parse status=%s reason=%u rx=%lu cap=%lu outer=%s type=%s cmd=%s value=%s remote=%s fields=%02X submit_seq=%u response_seq=%u",
        Rw_StatusName(status), (unsigned)diag->length_reason,
        (unsigned long)diag->received_length,
        (unsigned long)diag->destination_capacity, outer, type, command_id,
        value_length, remote, (unsigned)diag->parsed_fields,
        (unsigned)submit_seq, (unsigned)response_seq);
    /* This runs after Rw_Exchange has released CS and the SPI mutex. */
    trace_line(line);
}
static void report_trace(const RwTrace *trace)
{
    /* Called after Rw_Exchange has released every SPI CS and mutex. Keep UART
     * work in the logger task and cap each queue wait at 20 ms. */
    if (trace == NULL || trace->count == 0U) return;
    if (trace->count == 1U && trace->attempts[0].result == RW_OK &&
        trace->overflow == 0U) return;
    for (uint8_t i = 0; i < trace->count; ++i) {
        const RwAttemptTrace *a = &trace->attempts[i];
        char p1tx[33], p1rx[33], p2tx[33], p2rx[33], line[LOG_LINE_SIZE];
        compact_header(a->tx_phase1, p1tx);
        compact_header(a->rx_phase1, p1rx);
        compact_header(a->tx_phase2, p2tx);
        compact_header(a->rx_phase2, p2rx);
        (void)snprintf(line, sizeof(line),
            "RW007 try=%u/%u seq=%u TX1=%s TX2=%s", a->attempt,
            RW_MAX_ATTEMPTS, a->sequence, p1tx, p2tx);
        trace_line(line);
        (void)snprintf(line, sizeof(line),
            "RW007 try=%u seq=%u RX1=%s RX2=%s", a->attempt,
            a->sequence, p1rx, p2rx);
        trace_line(line);
        (void)snprintf(line, sizeof(line),
            "RW007 try=%u result=%s stage=%u HAL=%lu/%lu/%lu IRQ=%lu/%lu/%lu/%lu T=%lu/%lu/%lu/%lu",
            a->attempt, Rw_StatusName(a->result), a->failure_stage,
            (unsigned long)a->hal_phase1, (unsigned long)a->hal_phase2,
            (unsigned long)a->hal_payload, (unsigned long)a->irq_start,
            (unsigned long)a->irq_phase1, (unsigned long)a->irq_irq,
            (unsigned long)a->irq_phase2, (unsigned long)a->tick_start,
            (unsigned long)a->tick_phase1, (unsigned long)a->tick_irq,
            (unsigned long)a->tick_phase2);
        trace_line(line);
    }
    if (trace->overflow != 0U)
        report("RW007 trace overflow=1 retained=%u", trace->count);
}
static void logger(void *arg)
{
    (void)arg;
    char line[LOG_LINE_SIZE];
    for (;;) if (xQueueReceive(logs, line, portMAX_DELAY) == pdPASS)
        USART1_Log("%s", line);
}
static RwStatus command(uint32_t cmd, uint8_t *value, size_t cap, size_t *len,
                       uint16_t *submit_seq, uint16_t *response_seq)
{
    *submit_seq = 0U;
    *response_seq = 0U;
    RwStatus result = Rw_Command(tx, cmd);
    if (result != RW_OK) return result;
    uint8_t submission_done = 0U;
    uint16_t send_length = 16;
    uint32_t start = HAL_GetTick();
    *len = 0;
    do {
        uint16_t received = 0;
        result = Rw_Exchange(&transport, Spi2Bus_Io(), tx, send_length,
                             rx, sizeof(rx), &received);
        uint16_t exchange_seq = transport.sequence;
        if (submission_done == 0U) {
            *submit_seq = exchange_seq;
            submission_done = 1U;
        }
        report_trace(&transport.trace);
        if (result != RW_OK) return result;
        if (received) {
            RwResponseDiagnostics diag;
            *response_seq = exchange_seq;
            result = Rw_ResponseEx(rx, received, cmd, value, cap, len, &diag);
            report_response_diagnostic(&diag, result, *submit_seq, exchange_seq);
            if (result != RW_UNEXPECTED) return result;
        }
        /* Send each command once. Only read/drain afterward: no ambiguous
         * retransmission or duplicate success after a timeout. */
        send_length = 0;
        memset(tx, 0, sizeof(tx));
        if (!transport.pending) vTaskDelay(pdMS_TO_TICKS(2));
    } while ((uint32_t)(HAL_GetTick() - start) < 2000U);
    return RW_TIMEOUT;
}
static void worker(void *arg)
{
    (void)arg;
    /* Nominal 8 s at 32 kHz LSI; tolerance-dependent, not measured.
     * Fed by this worker, never by the log task or ISR. */
    watchdog.Instance = IWDG;
    watchdog.Init.Prescaler = IWDG_PRESCALER_64;
    watchdog.Init.Reload = 3999;
    if (HAL_IWDG_Init(&watchdog) != HAL_OK) Error_Handler();
    report("RW007 Stage 1: fixed-SPI firmware 2.x assumption; identification only");
    report("RW007 reset-assert PG11=%u IRQ=%lu", Spi2Bus_Pg11(), (unsigned long)Spi2Bus_IrqCount());
    RwStatus result = Spi2Bus_InitAndReset(xTaskGetCurrentTaskHandle());
    report("RW007 reset=%s ready=%u SPI2=%lu Hz", Rw_StatusName(result),
           Spi2Bus_ReadyLevel(), (unsigned long)Spi2Bus_ClockHz());
    uint32_t cr1=Spi2Bus_Cr1();
    unsigned br=(unsigned)((cr1>>3)&7U);
    report("SPI2 PCLK1=%lu CR1=0x%04lX BR=%u divisor=/%u CPOL=%u CPHA=%u order=%s duplex=%s",
        (unsigned long)Spi2Bus_Pclk1Hz(),(unsigned long)cr1,br,
        (unsigned)Rw_SpiDivisorFromBr((uint8_t)br), (unsigned)((cr1>>1)&1U),
        (unsigned)(cr1&1U),((cr1>>7)&1U)?"LSB":"MSB",
        ((cr1&(1U<<15))==0U && (cr1&(1U<<10))==0U)?"2LINE":"OTHER");
    const uint32_t commands[] = {RW_CMD_INIT, RW_CMD_SN, RW_CMD_VERSION, RW_CMD_MAC};
    for (unsigned i = 0; i < 4 && result == RW_OK; ++i) {
        /* Opaque response bytes; GET_SN has a 32-byte evidence-based maximum.
         * No terminator is needed because this value is never treated as text. */
        uint8_t value[RW_CMD_SN_MAX_VALUE_SIZE] = {0};
        size_t n = 0;
        uint16_t submit_seq = 0U, response_seq = 0U;
        const size_t caps[] = {0U, RW_CMD_SN_MAX_VALUE_SIZE,
                               RW_CMD_VERSION_MAX_VALUE_SIZE, 8U};
        (void)HAL_IWDG_Refresh(&watchdog);
        unsigned pg_before = Spi2Bus_Pg11();
        if (i == 0U) report("RW007 reset-release/ready PG11=%u IRQ=%lu", pg_before, (unsigned long)Spi2Bus_IrqCount());
        result = command(commands[i], value, caps[i], &n,
                         &submit_seq, &response_seq);
        unsigned pg_after = Spi2Bus_Pg11();
        uint32_t irq_after = Spi2Bus_IrqCount();
        if (i == 0U) report("RW007 first-spi-after result=%s stage=%u seq=%u HAL=%u PG11=%u IRQ=%lu",Rw_StatusName(result),transport.stage,transport.sequence,Spi2Bus_LastHalStatus(),pg_after,(unsigned long)irq_after);
        /* GET_SN is kept as opaque bytes and checked by the parser's length
         * contract; never assume a terminator or print the identifier. */
        if (result == RW_OK && i == 1U && n == 0U)
            result = RW_BAD_PACKET;
        if (result == RW_OK && i == 2U && !Rw_VersionTextValid(value, n))
            result = RW_BAD_PACKET;
        if (result == RW_OK && i == 3) {
            unsigned any = 0, all_ff = 1;
            for (unsigned j = 0; j < 6; ++j) { any |= value[j]; all_ff &= value[j] == 255; }
            if ((n != 6 && n != 8) || !any || all_ff || (value[0] & 1U))
                result = RW_BAD_PACKET;
        }
        report("RW007 cmd=%lu result=%s bytes=%u stage=%u submit_seq=%u response_seq=%u IRQ=%lu lastIRQtick=%lu",
               (unsigned long)commands[i], Rw_StatusName(result), (unsigned)n,
               transport.stage, (unsigned)submit_seq, (unsigned)response_seq,
               (unsigned long)Spi2Bus_IrqCount(),
               (unsigned long)Spi2Bus_IrqLastTick());
        if (result == RW_OK && (i == 1 || i == 2))
            report("RW007 %s validated bytes=%u", i == 1 ? "SN" : "version",
                   (unsigned)n);
        if (result == RW_OK && i == 3)
            report("RW007 MAC validated bytes=%u", (unsigned)n);
    }
    if (result != RW_OK) {
        const uint8_t *h = transport.last_header;
        report("RW007 last RX header=%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
            h[0],h[1],h[2],h[3],h[4],h[5],h[6],h[7],h[8],h[9],h[10],h[11],h[12],h[13],h[14],h[15]);
    }
    for (;;) {
        (void)HAL_IWDG_Refresh(&watchdog);
        report("RW007 state=%s error=%s ready=%u IRQ=%lu lastIRQtick=%lu heap=%u min=%u HWM=%u dropped=%lu trace_lost=%lu trace_overflow=%u",
            result == RW_OK ? "IDENTIFIED" : "FAULT", Rw_StatusName(result),
            Spi2Bus_ReadyLevel(), (unsigned long)Spi2Bus_IrqCount(), (unsigned long)Spi2Bus_IrqLastTick(),
            (unsigned)xPortGetFreeHeapSize(), (unsigned)xPortGetMinimumEverFreeHeapSize(),
            (unsigned)uxTaskGetStackHighWaterMark(NULL), (unsigned long)dropped,
            (unsigned long)trace_lost, (unsigned)transport.trace.overflow);
        HAL_GPIO_TogglePin(GPIOF, GPIO_PIN_12);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
void vApplicationMallocFailedHook(void) { Error_Handler(); }
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task; (void)name; Error_Handler();
}
int main(void)
{
    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
    HAL_Init(); SystemClock_Config(); USART1_Log_Init();
    USART1_Log("RT-Spark RW007 identification PoC | reset=0x%08lX", (unsigned long)RCC->CSR);
    __HAL_RCC_CLEAR_RESET_FLAGS();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    GPIO_InitTypeDef led = {0};
    led.Pin = GPIO_PIN_12; led.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_12, GPIO_PIN_SET);
    HAL_GPIO_Init(GPIOF, &led);
    logs = xQueueCreate(LOG_QUEUE_LENGTH, LOG_LINE_SIZE);
    if (!logs || xTaskCreate(logger, "wifi-log", 512, NULL, 1, NULL) != pdPASS ||
        xTaskCreate(worker, "rw007", 768, NULL, 2, NULL) != pdPASS) Error_Handler();
    vTaskStartScheduler();
    Error_Handler();
    return 0;
}
