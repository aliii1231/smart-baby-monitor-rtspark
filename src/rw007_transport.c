/* Modified HAL-free transport from the RW007 protocol reference.
 * Copyright (C) 2018 Real-Thread Information Technology Ltd.
 * SPDX-License-Identifier: Apache-2.0. See docs/attribution.md for pinned source.
 * No RT-Thread implementation dependencies; all waits, retries and storage are bounded. */
#include "rw007_transport.h"
#include <string.h>

RwHeaderClass Rw_ClassifyHeader(const uint8_t h[16], uint8_t phase, uint16_t seq)
{
    uint8_t any = 0;
    for (size_t i = 0; i < 16; ++i) any |= h[i];
    if (!any) return RW_HEADER_ALL_ZERO;
    RwSlaveHeader parsed;
    uint8_t rx_phase = (phase == 1U) ? 3U : 4U;
    return Rw_ParseHeader(h, rx_phase, seq, &parsed) == RW_OK
        ? RW_HEADER_NONZERO : RW_HEADER_INVALID;
}

void Rw_TraceReset(RwTrace *trace)
{
    if (trace != NULL) memset(trace, 0, sizeof(*trace));
}

uint8_t Rw_TraceAppend(RwTrace *trace, const RwAttemptTrace *attempt)
{
    if (trace == NULL || attempt == NULL) return 0U;
    if (trace->count >= RW_TRACE_CAPACITY) {
        trace->overflow = 1U;
        return 0U;
    }
    trace->attempts[trace->count++] = *attempt;
    return 1U;
}

static uint32_t sample(uint32_t (*fn)(void *), void *context)
{
    return fn != NULL ? fn(context) : 0U;
}

static uint8_t retryable(RwStatus status, uint8_t payload_attempted)
{
    /* Once command/data clocks have started, retrying could duplicate an
     * operation whose completion was only partially observed. */
    if (payload_attempted || status == RW_BUS_BUSY || status == RW_RX_TOO_SMALL)
        return 0U;
    return (status == RW_BAD_HEADER || status == RW_BAD_SEQUENCE ||
            status == RW_BAD_LENGTH || status == RW_NOT_READY ||
            status == RW_TIMEOUT || status == RW_IO_ERROR);
}

RwStatus Rw_Exchange(RwTransport *s, const RwIo *io,
                     const uint8_t tx[RW_PACKET_SIZE], uint16_t tx_length,
                     uint8_t *rx, size_t rx_capacity, uint16_t *rx_length)
{
    uint8_t header[RW_HEADER_SIZE];
    RwStatus result = RW_BAD_LENGTH;
    if (rx_length == NULL || s == NULL || io == NULL || tx == NULL || rx == NULL ||
        io->begin == NULL || io->end == NULL || io->transfer == NULL)
        return RW_BAD_LENGTH;
    *rx_length = 0U;
    s->stage = 0U;
    s->pending = 0U;
    Rw_TraceReset(&s->trace);
    if (rx_capacity > RW_PACKET_SIZE || tx_length > RW_PACKET_SIZE ||
        (tx_length != 0U && tx_length < 8U))
        return RW_BAD_LENGTH;

    /* Allocate exactly one sequence for the logical command. Every bounded
     * retry and both protocol phases reuse this value and the same tx packet. */
    s->sequence = Rw_NextSequence(s->sequence);
    const uint16_t sequence = s->sequence;

    for (uint8_t attempt = 1U; attempt <= RW_MAX_ATTEMPTS; ++attempt) {
        RwAttemptTrace trace = {0};
        RwSlaveHeader slave = {0};
        trace.attempt = attempt;
        trace.sequence = sequence;
        trace.tick_start = sample(io->tick, io->context);
        trace.irq_start = sample(io->irq_count, io->context);

        /* Phase 1: master command header; phase 3 is returned simultaneously. */
        s->stage = trace.failure_stage = 1U;
        Rw_Header(header, 1U, sequence, tx_length);
        memcpy(trace.tx_phase1, header, RW_HEADER_SIZE);
        memset(s->last_header, 0, sizeof(s->last_header));
        result = io->begin(io->context);
        if (result == RW_OK) {
            result = io->transfer(io->context, header, s->last_header, RW_HEADER_SIZE);
            memcpy(trace.rx_phase1, s->last_header, RW_HEADER_SIZE);
            trace.phase1_seen = 1U;
            trace.hal_phase1 = sample(io->hal_status, io->context);
            trace.tick_phase1 = sample(io->tick, io->context);
            trace.irq_phase1 = sample(io->irq_count, io->context);
            if (io->clear_irq != NULL) io->clear_irq(io->context);
            io->end(io->context);
            if (result == RW_OK)
                result = Rw_ParseHeader(s->last_header, 3U, sequence, &slave);
        }

        /* Never send phase 2 after an invalid phase-3 response. */
        if (result == RW_OK) {
            s->stage = trace.failure_stage = 3U;
            result = io->wait_irq != NULL
                ? io->wait_irq(io->context, 100U) : RW_TIMEOUT;
            trace.tick_irq = sample(io->tick, io->context);
            trace.irq_irq = sample(io->irq_count, io->context);
        }

        if (result == RW_OK) {
            /* Phase 2 header and any payload share one CS/mutex scope. */
            s->stage = trace.failure_stage = 2U;
            Rw_Header(header, 2U, sequence, tx_length);
            memcpy(trace.tx_phase2, header, RW_HEADER_SIZE);
            memset(s->last_header, 0, sizeof(s->last_header));
            result = io->begin(io->context);
            if (result == RW_OK) {
                result = io->transfer(io->context, header, s->last_header,
                                      RW_HEADER_SIZE);
                memcpy(trace.rx_phase2, s->last_header, RW_HEADER_SIZE);
                trace.phase2_seen = 1U;
                trace.hal_phase2 = sample(io->hal_status, io->context);
                if (result == RW_OK)
                    result = Rw_ParseHeader(s->last_header, 4U, sequence, &slave);
                if (result == RW_OK && tx_length != 0U && !slave.ready)
                    result = RW_NOT_READY;

                if (result == RW_OK) {
                    /* Widen before alignment and check both the advertised
                     * receive length and actual padded clock count. */
                    size_t payload = slave.length > tx_length
                        ? (size_t)slave.length : (size_t)tx_length;
                    size_t transfer_size = (payload + 3U) & ~(size_t)3U;
                    if ((size_t)slave.length > rx_capacity ||
                        transfer_size > rx_capacity) {
                        result = RW_RX_TOO_SMALL;
                    } else if (transfer_size != 0U) {
                        trace.payload_attempted = 1U;
                        result = io->transfer(io->context, tx, rx, transfer_size);
                        trace.hal_payload = sample(io->hal_status, io->context);
                    }
                }
                io->end(io->context);
                trace.tick_phase2 = sample(io->tick, io->context);
                trace.irq_phase2 = sample(io->irq_count, io->context);
            }
        }

        if (result == RW_OK) {
            /* A completion timeout after payload clocks is reported but not
             * retried: the command may already have been accepted. */
            s->stage = trace.failure_stage = 4U;
            result = io->wait_irq != NULL
                ? io->wait_irq(io->context, 100U) : RW_TIMEOUT;
        }

        trace.result = result;
        if (result == RW_OK) {
            *rx_length = slave.length;
            s->pending = slave.pending;
            s->stage = 5U;
        }
        (void)Rw_TraceAppend(&s->trace, &trace);
        if (result == RW_OK || attempt == RW_MAX_ATTEMPTS ||
            !retryable(result, trace.payload_attempted))
            return result;

        /* Match the pinned driver's bounded one-tick pause between failed
         * attempts, after CS and mutex cleanup. */
        if (io->retry_delay != NULL) io->retry_delay(io->context);
    }
    return result;
}
