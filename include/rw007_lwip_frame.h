#ifndef RW007_LWIP_FRAME_H
#define RW007_LWIP_FRAME_H

#include "rw007_protocol.h"

typedef enum {
    RW_LWIP_RX_INVALID,
    RW_LWIP_RX_STATION_ETHERNET,
    RW_LWIP_RX_CALLBACK
} RwLwipRxKind;

RwStatus RwLwipFrame_ClassifyRx(const uint8_t *packet, size_t packet_length,
                                RwLwipRxKind *kind, size_t *frame_length,
                                RwCallback *callback);
RwStatus RwLwipFrame_EncodeTx(RwWifiState state, const uint8_t *frame,
                              size_t frame_length, uint8_t *packet,
                              size_t packet_capacity, size_t *packet_length);
RwStatus RwLwipFrame_DecodeRx(RwWifiState state, const uint8_t *packet,
                              size_t packet_length, uint8_t *frame,
                              size_t frame_capacity, size_t *frame_length);

#endif
