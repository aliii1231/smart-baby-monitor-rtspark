#ifndef RW007_TCP_TEST_H
#define RW007_TCP_TEST_H

#include "lwip/err.h"
#include "rw007_tcp_lifecycle.h"

#include <stdint.h>

#define RW007_TCP_TEST_PORT 5001U

typedef struct {
    RwTcpState state;
    RwTcpFailure failure;
    int32_t error;
    uint32_t expected_bytes;
    uint32_t tx_bytes;
    uint32_t rx_bytes;
    uint8_t pcb_owned;
} RwTcpTestSnapshot;

err_t RwTcpTest_Start(void);
err_t RwTcpTest_LinkDown(void);
void RwTcpTest_GetSnapshot(RwTcpTestSnapshot *snapshot);
void RwTcpTest_DiagLwipInputCall(void);
void RwTcpTest_DiagLwipTimeoutCall(void);
void RwTcpTest_DiagLinkOutput(err_t result);
void RwTcpTest_LogDiagnostics(void);

#endif
