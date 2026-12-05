#ifndef RW007_TRANSPORT_H
#define RW007_TRANSPORT_H
#include "rw007_protocol.h"
#define RW_MAX_ATTEMPTS 3U
#define RW_TRACE_CAPACITY RW_MAX_ATTEMPTS

typedef struct {
    uint16_t sequence;
    uint8_t attempt, failure_stage, phase1_seen, phase2_seen;
    uint8_t payload_attempted;
    RwStatus result;
    uint8_t tx_phase1[RW_HEADER_SIZE], rx_phase1[RW_HEADER_SIZE];
    uint8_t tx_phase2[RW_HEADER_SIZE], rx_phase2[RW_HEADER_SIZE];
    uint32_t tick_start, tick_phase1, tick_irq, tick_phase2;
    uint32_t irq_start, irq_phase1, irq_irq, irq_phase2;
    uint32_t hal_phase1, hal_phase2, hal_payload;
} RwAttemptTrace;

typedef struct {
    uint8_t count, overflow;
    RwAttemptTrace attempts[RW_TRACE_CAPACITY];
} RwTrace;

/* Single owner; injected bus operations allow tests of the production engine. */
typedef struct {
    void *context;
    RwStatus (*begin)(void *);
    void (*end)(void *);
    RwStatus (*transfer)(void *, const uint8_t *, uint8_t *, size_t);
    void (*clear_irq)(void *);
    RwStatus (*wait_irq)(void *, uint32_t timeout_ms);
    uint32_t (*tick)(void *);
    uint32_t (*irq_count)(void *);
    uint32_t (*hal_status)(void *);
    void (*retry_delay)(void *);
} RwIo;
typedef struct {
    uint16_t sequence;
    uint8_t stage, last_header[16], pending;
    RwTrace trace;
} RwTransport;
typedef enum { RW_HEADER_ALL_ZERO, RW_HEADER_NONZERO, RW_HEADER_INVALID } RwHeaderClass;
RwHeaderClass Rw_ClassifyHeader(const uint8_t header[16], uint8_t expected_phase,
                                uint16_t expected_sequence);
void Rw_TraceReset(RwTrace *trace);
uint8_t Rw_TraceAppend(RwTrace *trace, const RwAttemptTrace *attempt);
RwStatus Rw_Exchange(RwTransport *state, const RwIo *io,
                     const uint8_t tx[RW_PACKET_SIZE], uint16_t tx_length,
                     uint8_t *rx, size_t rx_capacity, uint16_t *rx_length);
#endif
